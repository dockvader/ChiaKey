#!/usr/bin/env bash
# Runs GNOME Shell (X11) on a virtual screen with 千秋 as the second input
# source, focuses a text box, and records what the shell got: the engine's
# properties, the panel indicator's text, the keyboard menu's items and a
# screenshot with the menu open.  Run inside dbus-run-session.
# Usage: probe.sh LABEL OUTDIR [MODE]
#   normal        GNOME Shell starts IBus itself (as on a fresh login)
#   daemon-first  ibus-daemon is already running with its own panel when the
#                 shell starts (as when im-config or a startup entry runs it)
#   restart       `ibus restart` while the shell is running
set -u
exec 2>&1
label=$1
out=$2
mode=${3:-normal}
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
export DISPLAY=:99 XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=GNOME \
  GTK_IM_MODULE=ibus QT_IM_MODULE=ibus XMODIFIERS=@im=ibus NO_AT_BRIDGE=1

Xvfb :99 -screen 0 1280x800x24 >/dev/null 2>&1 &
xvfb=$!
sleep 3
if [ "$mode" = daemon-first ]; then
  ibus-daemon --xim --daemonize --replace
  sleep 4
fi
gsettings set org.gnome.desktop.input-sources sources "[('xkb', 'us'), ('ibus', 'chiakey')]"
gnome-shell --x11 --replace --unsafe-mode >"$out/$label-shell.log" 2>&1 &
shell=$!

ev() {
  gdbus call --session --dest org.gnome.Shell --object-path /org/gnome/Shell \
    --method org.gnome.Shell.Eval "$1" 2>&1
}
ready=no
for _ in $(seq 90); do
  if ev '1' | grep -q true; then ready=yes; break; fi
  sleep 1
done
echo "shell answering Eval: $ready" >"$out/$label.txt"
sleep 8
{
  echo "== $label ($mode)"
  echo "-- activate 千秋"
  ev 'imports.ui.status.keyboard.getInputSourceManager().inputSources[1].activate(true); "ok"'
  sleep 3
  python3 "$here/entry.py" &
  app=$!
  sleep 8
  if [ "$mode" = restart ]; then
    echo "-- ibus restart"
    ibus restart
    sleep 10
    kill "$app" 2>/dev/null
    python3 "$here/entry.py" &
    app=$!
    sleep 8
  fi
  echo "-- ibus-daemon"
  pgrep -a ibus-daemon
  pgrep -a ibus-ui || echo "no ibus-ui panel"
  echo "-- what the shell has for the current source"
  ev 'const m = imports.ui.status.keyboard.getInputSourceManager(); const s = m.currentSource; let keys = []; if (s.properties) for (let i = 0, p; (p = s.properties.get(i)); i++) keys.push(p.get_key() + ":" + (p.get_symbol ? (p.get_symbol() ? p.get_symbol().get_text() : "") : "")); let label = ""; try { label = imports.ui.main.panel.statusArea.keyboard._indicatorLabels[s.index].get_text(); } catch (e) { label = String(e); } let engine = ""; try { engine = m._ibusManager._currentEngineName; } catch (e) {} JSON.stringify({id: s.id, engine: engine, properties: keys, indicator: label})'
  echo "-- the keyboard menu"
  ev 'imports.ui.main.panel.statusArea.keyboard.menu.open(); "ok"'
  sleep 2
  import -window root "$out/$label.png"
  ev 'JSON.stringify(imports.ui.main.panel.statusArea.keyboard.menu._getMenuItems().map(i => i.label ? i.label.text : i.constructor.name))'
  echo "-- ibus"
  ibus engine 2>&1
  echo "-- engine process"
  pgrep -af ibus-engine-chiakey || echo "not running"
  kill "$app" 2>/dev/null
} 2>&1 | tee -a "$out/$label.txt"
kill "$shell" 2>/dev/null
sleep 2
pkill -f ibus-ui-gtk3 2>/dev/null
pkill -f ibus-x11 2>/dev/null
pkill -f ibus-daemon 2>/dev/null
pkill -f ibus-engine-chiakey 2>/dev/null
kill "$xvfb" 2>/dev/null
sleep 2
exit 0
