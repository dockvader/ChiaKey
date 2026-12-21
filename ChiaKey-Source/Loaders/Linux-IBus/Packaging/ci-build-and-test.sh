#!/usr/bin/env bash
# What CI runs on every distribution: build, unit tests, the IBus end-to-end
# test, the package, then the same end-to-end test on the installed package.
# Usage: Packaging/ci-build-and-test.sh BUILD_DIR LEXICON_DIR
# Builds the distribution's own package type (.deb or .rpm, CMakeLists.txt).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
HOST="$(cd "$HERE/.." && pwd)"
BUILD="$1"
LEXICON="$(cd "$2" && pwd)"
SUDO=""
[[ "$(id -u)" -ne 0 ]] && SUDO=sudo

echo "::group::Build"
cmake -S "$HOST" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCHIAKEY_LEXICON_DIR="$LEXICON"
cmake --build "$BUILD"
BUILD="$(cd "$BUILD" && pwd)"
echo "::endgroup::"

echo "::group::Unit tests"
CHIAKEY_TEST_LEXICON_DB="$LEXICON/lexicon.db" ctest --test-dir "$BUILD" --output-on-failure
echo "::endgroup::"

echo "::group::IBus end-to-end test (build tree)"
"$HOST/Tests/run-ibus-e2e.sh" "$BUILD" "$LEXICON"
echo "::endgroup::"

echo "::group::Package"
(cd "$BUILD" && cpack)
shopt -s nullglob
packages=("$BUILD"/ibus-chiakey_*.deb "$BUILD"/ibus-chiakey_*.rpm)
[[ ${#packages[@]} -eq 1 ]] || { echo "expected one package, got: ${packages[*]}" >&2; exit 1; }
package="${packages[0]}"
echo "::endgroup::"

echo "::group::Install $(basename "$package")"
case "$package" in
  *.deb)
    $SUDO apt-get install -y -q "$package"
    dpkg-deb -f "$package" Depends ;;
  *.rpm)
    $SUDO dnf install -y "$package"
    rpm -qpR "$package" | grep -v '^rpmlib' ;;
esac
echo "::endgroup::"

echo "::group::IBus end-to-end test (installed package)"
"$HOST/Tests/run-ibus-e2e.sh" --installed
echo "::endgroup::"
