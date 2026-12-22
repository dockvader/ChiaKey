#!/usr/bin/env python3
"""Types through a real IBus input context into ibus-engine-chiakey.

Run by run-ibus-e2e.sh inside its own D-Bus session and ibus-daemon.
Usage: ibus_e2e.py [fixture]
"""
import sys
import time

import gi

gi.require_version("IBus", "1.0")
from gi.repository import GLib, IBus  # noqa: E402

FIXTURE = len(sys.argv) > 1 and sys.argv[1] == "fixture"
failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures += 1


def pump(seconds=0.15):
    context = GLib.MainContext.default()
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        while context.pending():
            context.iteration(False)
        time.sleep(0.01)


IBus.init()
bus = IBus.Bus()
for _ in range(100):
    if bus.is_connected():
        break
    pump(0.1)
check(bus.is_connected(), "connected to ibus-daemon")
names = [engine.get_name() for engine in bus.list_engines()]
check("chiakey" in names, "ibus-daemon lists the chiakey engine")

ic = bus.create_input_context("chiakey-e2e")
ic.set_capabilities(IBus.Capabilite.PREEDIT_TEXT | IBus.Capabilite.FOCUS |
                    IBus.Capabilite.LOOKUP_TABLE | IBus.Capabilite.PROPERTY |
                    IBus.Capabilite.AUXILIARY_TEXT)
commits, preedits, tables = [], [], []
ic.connect("commit-text", lambda _ic, text: commits.append(text.get_text()))
ic.connect("update-preedit-text",
           lambda _ic, text, cursor, visible: preedits.append((text.get_text(), cursor, visible)))
ic.connect("hide-preedit-text", lambda _ic: preedits.append(("", 0, False)))


def on_table(_ic, table, visible):
    count = table.get_number_of_candidates()
    tables.append(([table.get_candidate(i).get_text() for i in range(count)], visible))


ic.connect("update-lookup-table", on_table)
ic.connect("hide-lookup-table", lambda _ic: tables.append(([], False)))

ic.focus_in()
# The global engine, as GNOME sets it: newer IBus ignores a client's own
# InputContext.SetEngine.
check(bus.set_global_engine("chiakey"), "ibus-daemon switches to chiakey")
for _ in range(50):
    pump(0.1)
    engine = bus.get_global_engine()
    if engine is not None and engine.get_name() == "chiakey":
        break
check(engine is not None and engine.get_name() == "chiakey", "chiakey is the engine in use")
pump(0.5)


def key(keyval, state=0):
    handled = ic.process_key_event(keyval, 0, state)
    pump()
    return handled


def type_keys(keys):
    for character in keys:
        key(ord(character))


type_keys("su3cl3")
check(preedits and preedits[-1][0] == "你好" and preedits[-1][2],
      "preedit shows 你好: %r" % (preedits[-1:],))
check(key(IBus.KEY_Return), "Return is taken")
check(commits[-1:] == ["你好"], "commits 你好: %r" % commits)
check(not key(IBus.KEY_Return), "Return with nothing composed goes to the app")

type_keys("su3")
check(key(IBus.KEY_space), "Space is taken while composing")
check(tables and tables[-1][1] and tables[-1][0][:1] == ["你"],
      "the lookup table opens with 你 first: %r" % (tables[-1:],))
if FIXTURE:
    candidates = tables[-1][0]
    index = candidates.index("𠇍") if "𠇍" in candidates else -1
    check(index >= 0, "the non-BMP candidate reaches the client")
    check(key(ord(str(index + 1))), "its selection key is taken")
else:
    check(key(ord("1")), "selection key 1 is taken")
check(not tables[-1][1], "the lookup table closes")
key(IBus.KEY_Return)
check(len(commits) == 2 and commits[-1] != "", "commits the pick: %r" % commits[-1:])

# a lone Shift switches to English
key(IBus.KEY_Shift_L)
key(IBus.KEY_Shift_L, IBus.ModifierType.SHIFT_MASK | IBus.ModifierType.RELEASE_MASK)
check(not key(ord("s")), "after a lone Shift, letters go to the app")
key(IBus.KEY_Shift_L)
key(IBus.KEY_Shift_L, IBus.ModifierType.SHIFT_MASK | IBus.ModifierType.RELEASE_MASK)
check(key(ord("s")), "a second Shift brings Chinese back")
ic.reset()
pump()

# a password field: every key reaches the app untouched, nothing composes
preedits_before = len(preedits)
ic.set_content_type(IBus.InputPurpose.PASSWORD, 0)
pump()
check(not key(ord("s")) and not key(ord("u")) and not key(ord("3")),
      "in a password field, keys go to the app")
check(not [p for p in preedits[preedits_before:] if p[0]],
      "in a password field, no Bopomofo is shown")
ic.set_content_type(IBus.InputPurpose.FREE_FORM, 0)
pump()
check(key(ord("s")), "after the password field, typing composes again")
ic.reset()
pump()

ic.focus_out()
pump()
print("all passed" if failures == 0 else "%d failed" % failures, flush=True)
sys.exit(0 if failures == 0 else 1)
