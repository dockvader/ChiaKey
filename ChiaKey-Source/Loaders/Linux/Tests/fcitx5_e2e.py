#!/usr/bin/env python3
"""Types through a real Fcitx 5 input context into the chiakey addon, over the
D-Bus interface the GTK and Qt input modules use (org.fcitx.Fcitx.InputContext1).
Run by run-fcitx5-e2e.sh inside its own D-Bus session and fcitx5.
Usage: fcitx5_e2e.py [fixture]
"""

import sys
import time

from gi.repository import Gio, GLib

FIXTURE = len(sys.argv) > 1 and sys.argv[1] == "fixture"
SERVICE = "org.fcitx.Fcitx5"
IC_INTERFACE = "org.fcitx.Fcitx.InputContext1"

# fcitx-utils/capabilityflags.h
PREEDIT = 1 << 1
PASSWORD = 1 << 3
FORMATTED_PREEDIT = 1 << 4
CLIENT_SIDE_INPUT_PANEL = 1 << 39

# X keysyms and modifier bits, as Fcitx takes them
KEY_RETURN = 0xFF0D
KEY_SPACE = 0x20
KEY_SHIFT_L = 0xFFE1
KEY_SHIFT_R = 0xFFE2
SHIFT_MASK = 1 << 0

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


bus = Gio.bus_get_sync(Gio.BusType.SESSION)


def call(path, interface, method, args=None, reply=None):
    return bus.call_sync(SERVICE, path, interface, method, args,
                         GLib.VariantType(reply) if reply else None,
                         Gio.DBusCallFlags.NONE, 5000, None)


def controller(method, args=None, reply=None):
    return call("/controller", "org.fcitx.Fcitx.Controller1", method, args, reply)


# the frontend answers once fcitx5 has loaded its addons
created = None
for _ in range(100):
    try:
        created = call("/org/freedesktop/portal/inputmethod", "org.fcitx.Fcitx.InputMethod1",
                       "CreateInputContext",
                       GLib.Variant("(a(ss))", ([("program", "chiakey-e2e")],)))
        break
    except GLib.Error:
        pump(0.1)
check(created is not None, "fcitx5 creates an input context over D-Bus")
if created is None:
    sys.exit(1)
path = created.unpack()[0]

introspection = call(path, "org.freedesktop.DBus.Introspectable", "Introspect").unpack()[0]
has_select = 'name="SelectCandidate"' in introspection  # Fcitx 5.1 and later
has_paging = 'name="NextPage"' in introspection

commits, preedits, panels = [], [], []


def on_signal(_connection, _sender, _path, _interface, signal, parameters):
    values = parameters.unpack()
    if signal == "CommitString":
        commits.append(values[0])
    elif signal == "UpdateFormattedPreedit":
        preedits.append("".join(text for text, _format in values[0]))
    elif signal == "UpdateClientSideUI":
        (preedit, _cursor, aux_up, _aux_down, candidates, index, _layout,
         has_prev, has_next) = values
        panels.append({
            "candidates": [text for _label, text in candidates],
            "labels": [label for label, _text in candidates],
            "index": index,
            "prev": has_prev,
            "next": has_next,
            "aux": "".join(text for text, _format in aux_up),
        })


bus.signal_subscribe(SERVICE, IC_INTERFACE, None, path, None, Gio.DBusSignalFlags.NONE, on_signal)

capability = PREEDIT | FORMATTED_PREEDIT | CLIENT_SIDE_INPUT_PANEL
call(path, IC_INTERFACE, "SetCapability", GLib.Variant("(t)", (capability,)))
call(path, IC_INTERFACE, "FocusIn")
pump(0.3)
controller("SetCurrentIM", GLib.Variant("(s)", ("chiakey",)))
current = ""
for _ in range(50):
    pump(0.1)
    current = controller("CurrentInputMethod", reply="(s)").unpack()[0]
    if current == "chiakey":
        break
check(current == "chiakey", "chiakey is the input method in use (%r)" % current)
pump(0.3)


def key(keyval, state=0, release=False):
    handled = call(path, IC_INTERFACE, "ProcessKeyEvent",
                   GLib.Variant("(uuubu)", (keyval, 0, state, release, 0)), "(b)").unpack()[0]
    pump()
    return handled


def tap(keyval):
    handled = key(keyval)
    key(keyval, 0, True)
    return handled


def type_keys(keys):
    for character in keys:
        tap(ord(character))


def candidates():
    return panels[-1]["candidates"] if panels else []


type_keys("su3cl3")
check(preedits and preedits[-1] == "你好", "preedit shows 你好: %r" % preedits[-1:])
check(tap(KEY_RETURN), "Return is taken")
check(commits[-1:] == ["你好"], "commits 你好: %r" % commits)
check(not tap(KEY_RETURN), "Return with nothing composed goes to the app")

type_keys("su3")
check(tap(KEY_SPACE), "Space is taken while composing")
check(candidates()[:1] == ["你"], "the candidate list opens with 你 first: %r" % candidates())
check(panels and panels[-1]["labels"][:1] and panels[-1]["labels"][0].startswith("1"),
      "candidates are labelled with the selection keys: %r" % (panels[-1]["labels"][:3],))
if FIXTURE:
    listed = candidates()
    index = listed.index("𠇍") if "𠇍" in listed else -1
    check(index >= 0, "the non-BMP candidate reaches the client")
    check(tap(ord(str(index + 1))), "its selection key is taken")
else:
    check(tap(ord("1")), "selection key 1 is taken")
check(not candidates(), "the candidate list closes")
tap(KEY_RETURN)
check(len(commits) == 2 and commits[-1] != "", "commits the pick: %r" % commits[-1:])

if has_select:
    type_keys("su3")
    tap(KEY_SPACE)
    listed = candidates()
    want = "妳" if "妳" in listed else (listed[1] if len(listed) > 1 else "")
    call(path, IC_INTERFACE, "SelectCandidate", GLib.Variant("(i)", (listed.index(want),)))
    pump()
    check(not candidates(), "a clicked candidate closes the list")
    tap(KEY_RETURN)
    check(commits[-1:] == [want], "commits the clicked candidate %r: %r" % (want, commits[-1:]))

if has_paging and not FIXTURE:
    # 的 has many candidates: the page buttons ask the engine for the next page
    type_keys("2k7")
    tap(KEY_SPACE)
    first = candidates()
    check(panels and panels[-1]["next"], "a long list says it has a next page")
    call(path, IC_INTERFACE, "NextPage")
    pump()
    check(candidates() and candidates() != first and panels[-1]["prev"],
          "the next page button shows the next page")
    call(path, IC_INTERFACE, "PrevPage")
    pump()
    check(candidates() == first, "the previous page button goes back")
    call(path, IC_INTERFACE, "Reset")
    pump()

# A lone left Shift is Fcitx's own "temporarily switch input method" key by
# default: it reaches the English keyboard before chiakey sees the release.
# Either way the letters must go to the app, and a second one comes back.
tap(KEY_SHIFT_L)
check(not tap(ord("s")), "after a lone left Shift, letters go to the app")
print("      (left Shift switched to %r)" % controller("CurrentInputMethod", reply="(s)").unpack()[0])
tap(KEY_SHIFT_L)
check(controller("CurrentInputMethod", reply="(s)").unpack()[0] == "chiakey",
      "a second left Shift is back in chiakey")
check(tap(ord("s")), "and types Chinese again")
call(path, IC_INTERFACE, "Reset")
pump()

# the right Shift is chiakey's own: its mode switches, the input method stays
tap(KEY_SHIFT_R)
check(not tap(ord("s")), "after a lone right Shift, letters go to the app")
check(controller("CurrentInputMethod", reply="(s)").unpack()[0] == "chiakey",
      "the right Shift switched chiakey's own mode, not the input method")
tap(KEY_SHIFT_R)
check(tap(ord("s")), "a second right Shift brings Chinese back")
call(path, IC_INTERFACE, "Reset")
pump()

# a password field: every key reaches the app untouched, nothing composes
preedits_before = len(preedits)
call(path, IC_INTERFACE, "SetCapability", GLib.Variant("(t)", (capability | PASSWORD,)))
pump()
check(not tap(ord("s")) and not tap(ord("u")) and not tap(ord("3")),
      "in a password field, keys go to the app")
check(not [p for p in preedits[preedits_before:] if p], "in a password field, no Bopomofo is shown")
call(path, IC_INTERFACE, "SetCapability", GLib.Variant("(t)", (capability,)))
pump()
check(tap(ord("s")), "after the password field, typing composes again")
call(path, IC_INTERFACE, "Reset")
pump()

# focus out with something composed: a client that does not commit the
# preedit itself gets it committed
type_keys("su3cl3")
call(path, IC_INTERFACE, "FocusOut")
pump()
check(commits[-1:] == ["你好"], "focus out commits what was composed: %r" % commits[-1:])

call(path, IC_INTERFACE, "DestroyIC")
pump()
print("all passed" if failures == 0 else "%d failed" % failures, flush=True)
sys.exit(0 if failures == 0 else 1)
