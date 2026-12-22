#!/usr/bin/env bash
# What CI runs on every distribution: build both hosts, unit tests, the IBus
# and Fcitx 5 end-to-end tests on the build tree, the three packages, then the
# same end-to-end tests on the installed packages.
# Usage: Packaging/ci-build-and-test.sh BUILD_DIR LEXICON_DIR
# Builds the distribution's own package type (.deb or .rpm, CMakeLists.txt)
# and leaves the packages in BUILD_DIR/packages.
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

echo "::group::Fcitx 5 end-to-end test (build tree)"
"$HOST/Tests/run-fcitx5-e2e.sh" "$BUILD" "$LEXICON"
echo "::endgroup::"

echo "::group::Packages"
OUT="$BUILD/packages"
rm -rf "$OUT"
mkdir -p "$OUT"
(cd "$BUILD" && cpack)
shopt -s nullglob
programs=("$BUILD"/ibus-chiakey_*.deb "$BUILD"/fcitx5-chiakey_*.deb
          "$BUILD"/ibus-chiakey_*.rpm "$BUILD"/fcitx5-chiakey_*.rpm)
[[ ${#programs[@]} -eq 2 ]] || { echo "expected two program packages, got: ${programs[*]}" >&2; exit 1; }
cp "${programs[@]}" "$OUT/"
"$HERE/make-data-package.sh" "$BUILD" "$OUT"
ls -l "$OUT"
echo "::endgroup::"

echo "::group::Install the packages"
packages=("$OUT"/*)
case "${packages[0]}" in
  *.deb)
    # with the Recommends a user gets (the Fcitx frontends for GTK and Qt)
    $SUDO apt-get install -y -q "${packages[@]}"
    for package in "${packages[@]}"; do
      echo "$(basename "$package"):"
      dpkg-deb -f "$package" Depends Recommends
    done ;;
  *.rpm)
    $SUDO dnf install -y "${packages[@]}"
    for package in "${packages[@]}"; do
      echo "$(basename "$package"):"
      rpm -qpR "$package" | grep -v '^rpmlib' || true
    done ;;
esac
echo "::endgroup::"

echo "::group::IBus end-to-end test (installed packages)"
"$HOST/Tests/run-ibus-e2e.sh" --installed
echo "::endgroup::"

echo "::group::Fcitx 5 end-to-end test (installed packages)"
"$HOST/Tests/run-fcitx5-e2e.sh" --installed
echo "::endgroup::"
