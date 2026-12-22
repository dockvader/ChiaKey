#!/usr/bin/env bash
# End-to-end test through Fcitx 5: a private D-Bus session runs fcitx5 with
# only its D-Bus frontend, the keyboard and chiakey, and fcitx5_e2e.py types
# into an input context the way GTK and Qt apps do.
# Usage: Tests/run-fcitx5-e2e.sh BUILD_DIR [LEXICON_DIR]
#        Tests/run-fcitx5-e2e.sh --installed [fixture]
# With a build tree and no LEXICON_DIR it uses a fixture lexicon made by the
# build's chiakey_make_fixture_lexicon. --installed tests the packages
# installed in /usr as they are.
# Needs fcitx5 (with its dbus and dbusfrontend addons), dbus and python3-gi.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/chiakey-fcitx5.XXXXXX")"
# a frontend fcitx5 loads anyway may still be writing as it exits
trap 'rm -rf "$WORK" 2>/dev/null || { sleep 1; rm -rf "$WORK" 2>/dev/null; } || true' EXIT

INSTALLED=0
MODE=real
if [[ "${1:-}" == --installed ]]; then
  INSTALLED=1
  [[ "${2:-}" == fixture ]] && MODE=fixture
else
  BUILD="$(cd "$1" && pwd)"
  if [[ $# -ge 2 ]]; then
    LEXICON="$(cd "$2" && pwd)/lexicon.db"
  else
    MODE=fixture
    mkdir -p "$WORK/lexicon"
    "$BUILD/chiakey_make_fixture_lexicon" "$WORK/lexicon"
    LEXICON="$WORK/lexicon/lexicon.db"
  fi
fi

mkdir -p "$WORK/config/fcitx5" "$WORK/data" "$WORK/cache" "$WORK/share/fcitx5"
export XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/data" XDG_CACHE_HOME="$WORK/cache"
# English and chiakey, as a user who added chiakey would have
cat > "$WORK/config/fcitx5/profile" <<'EOF'
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=chiakey

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=chiakey
Layout=

[GroupOrder]
0=Default
EOF

if [[ $INSTALLED -eq 0 ]]; then
  # the build tree's addon and its conf files in front of the system's
  cp -r "$BUILD/fcitx5/addon" "$BUILD/fcitx5/inputmethod" "$WORK/share/fcitx5/"
  export XDG_DATA_DIRS="$WORK/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
  system_addons="$(dirname "$(find /usr/lib /usr/lib64 -name libdbusfrontend.so -path '*fcitx5*' 2>/dev/null | head -1)")"
  export FCITX_ADDON_DIRS="$BUILD:$system_addons"
  export CHIAKEY_LEXICON_DB="$LEXICON"
fi

# the first Python with the GObject bindings (python3-gi is built for the
# distribution's own Python, which another one on PATH may not be)
PYTHON_GI=""
for candidate in ${PYTHON:-} python3 /usr/bin/python3 /usr/bin/python3.*; do
  [[ "$candidate" == *-config ]] && continue
  if command -v "$candidate" >/dev/null && "$candidate" -c 'import gi' 2>/dev/null; then
    PYTHON_GI="$candidate"
    break
  fi
done
[[ -n "$PYTHON_GI" ]] || { echo "no Python with python3-gi" >&2; exit 1; }
OTHER_ADDONS=classicui,clipboard,emoji,fcitx4frontend,ibusfrontend,imselector,kimpanel
OTHER_ADDONS+=,notificationitem,notifications,quickphrase,spell,unicode,virtualkeyboard
OTHER_ADDONS+=,wayland,waylandim,xcb,xim
export PYTHON_GI MODE HERE OTHER_ADDONS

# no display: Fcitx runs with only the addons the test needs
unset DISPLAY WAYLAND_DISPLAY
status=0
dbus-run-session -- bash -c '
  # "all" is new in Fcitx 5.1; Fcitx 5.0 (Ubuntu 22.04) needs the names
  fcitx5 --disable=all,$OTHER_ADDONS --enable=dbus,dbusfrontend,keyboard,chiakey \
    >"$XDG_CACHE_HOME/fcitx5.log" 2>&1 &
  fcitx=$!
  arg=""
  [[ "$MODE" == fixture ]] && arg=fixture
  "$PYTHON_GI" "$HERE/fcitx5_e2e.py" $arg
  status=$?
  kill "$fcitx" 2>/dev/null
  wait "$fcitx" 2>/dev/null
  exit $status
' || status=$?
if [[ $status -ne 0 ]]; then
  echo "--- fcitx5 log" >&2
  grep -vE "^/lib|^/usr/lib|^fcitx5\(" "$WORK/cache/fcitx5.log" | tail -40 >&2 || true
fi
exit $status
