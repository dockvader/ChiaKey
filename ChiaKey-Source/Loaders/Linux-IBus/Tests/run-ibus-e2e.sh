#!/usr/bin/env bash
# End-to-end test through IBus: a private D-Bus session and ibus-daemon start
# the engine from a component file, and ibus_e2e.py types into an input context.
# Usage: Tests/run-ibus-e2e.sh BUILD_DIR [LEXICON_DIR]
#        Tests/run-ibus-e2e.sh --installed [fixture]
# With a build tree and no LEXICON_DIR it uses a fixture lexicon made by the
# build's chiakey_make_fixture_lexicon. --installed tests the package installed
# in /usr as is; pass fixture when that package carries the fixture lexicon.
# Needs ibus, dbus and python3-gi (gir1.2-ibus-1.0).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/chiakey-ibus.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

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

mkdir -p "$WORK/component" "$WORK/config" "$WORK/data" "$WORK/cache"
export XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/data" XDG_CACHE_HOME="$WORK/cache"
if [[ $INSTALLED -eq 0 ]]; then
  sed -e "s#<exec>.*</exec>#<exec>$BUILD/ibus-engine-chiakey --ibus</exec>#" \
    "$BUILD/chiakey.xml" > "$WORK/component/chiakey.xml"
  # the system directory too: the daemon needs its own config component
  export IBUS_COMPONENT_PATH="$WORK/component:/usr/share/ibus/component"
  export CHIAKEY_LEXICON_DB="$LEXICON"
fi
export CHIAKEY_E2E_MODE="$MODE"
# the first Python with the GObject bindings (python3-gi is built for the
# distribution's own Python, which another one on PATH may not be)
CHIAKEY_E2E_PYTHON=""
for candidate in ${PYTHON:-} python3 /usr/bin/python3 /usr/bin/python3.*; do
  [[ "$candidate" == *-config ]] && continue
  if command -v "$candidate" >/dev/null && "$candidate" -c 'import gi' 2>/dev/null; then
    CHIAKEY_E2E_PYTHON="$candidate"
    break
  fi
done
[[ -n "$CHIAKEY_E2E_PYTHON" ]] || { echo "no Python with python3-gi" >&2; exit 1; }
export CHIAKEY_E2E_PYTHON

dbus-run-session -- bash -c '
  ibus-daemon --replace --panel=disable --emoji-extension=disable --cache=none \
    >"$XDG_CACHE_HOME/ibus-daemon.log" 2>&1 &
  # "ibus address" prints (null) until the daemon is listening
  for _ in $(seq 100); do
    address="$(ibus address 2>/dev/null || true)"
    [[ "$address" == unix:* ]] && break
    sleep 0.1
  done
  export IBUS_ADDRESS="$address"
  status=0
  "$CHIAKEY_E2E_PYTHON" "'"$HERE"'/ibus_e2e.py" "$CHIAKEY_E2E_MODE" || status=$?
  ibus exit >/dev/null 2>&1 || true
  if [[ $status -ne 0 ]]; then echo "--- ibus-daemon log"; cat "$XDG_CACHE_HOME/ibus-daemon.log"; fi
  exit $status
'
