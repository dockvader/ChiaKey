#!/usr/bin/env bash
# Makes chiakey-data, the lexicon and icon that ibus-chiakey and fcitx5-chiakey
# both read, from a build configured with CHIAKEY_LEXICON_DIR (its "data"
# install component). It changes only with the lexicon, so it is versioned by
# the lexicon's tag, not by the programs, and the same file serves every
# release of a distribution family:
#   chiakey-data_2026.12.7_all.deb      Debian, Ubuntu
#   chiakey-data_2026.12.7_noarch.rpm   Fedora
# Usage: Packaging/make-data-package.sh BUILD_DIR OUT_DIR
set -euo pipefail

BUILD="$(cd "$1" && pwd)"
mkdir -p "$2"
OUT="$(cd "$2" && pwd)"
VERSION="$(cat "$BUILD/data-version.txt")"
# the first programs that no longer carry the lexicon themselves
SPLIT_VERSION=2.1.0
WORK="$(mktemp -d "${TMPDIR:-/tmp}/chiakey-data.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

ROOT="$WORK/root"
DESTDIR="$ROOT" cmake --install "$BUILD" --component data >/dev/null
[[ -f "$ROOT/usr/share/chiakey/LexiconV2/lexicon.db" ]] || {
  echo "the build has no lexicon (CHIAKEY_LEXICON_DIR)" >&2
  exit 1
}
SUMMARY="Lexicon for the ChiaKey input method (IBus and Fcitx 5)"
DESCRIPTION="千秋輸入法的詞庫（LexiconV2 $VERSION）與圖示，IBus 版與 Fcitx 5 版共用。"

if [[ -f /etc/debian_version ]]; then
  mkdir -p "$ROOT/DEBIAN"
  size="$(du -sk --exclude=DEBIAN "$ROOT" | cut -f1)"
  # Replaces/Breaks: older ibus-chiakey packages carried these files
  cat > "$ROOT/DEBIAN/control" <<EOF
Package: chiakey-data
Version: $VERSION
Architecture: all
Maintainer: ChiaKey contributors <https://github.com/chiakich/ChiaKey>
Section: utils
Priority: optional
Installed-Size: $size
Replaces: ibus-chiakey (<< $SPLIT_VERSION)
Breaks: ibus-chiakey (<< $SPLIT_VERSION)
Homepage: https://github.com/chiakich/ChiaKey
Description: $SUMMARY
 $DESCRIPTION
EOF
  dpkg-deb --root-owner-group -Zxz --build "$ROOT" "$OUT/chiakey-data_${VERSION}_all.deb" >/dev/null
  echo "$OUT/chiakey-data_${VERSION}_all.deb"
else
  mkdir -p "$WORK/rpm/SPECS"
  # rpm has no Replaces: the Conflicts makes an older ibus-chiakey upgrade in
  # the same transaction, which releases the files
  cat > "$WORK/rpm/SPECS/chiakey-data.spec" <<EOF
Name:           chiakey-data
Version:        $VERSION
Release:        1
Summary:        $SUMMARY
License:        BSD
URL:            https://github.com/chiakich/ChiaKey
BuildArch:      noarch
Conflicts:      ibus-chiakey < $SPLIT_VERSION

%description
$DESCRIPTION

%install
cp -a "$ROOT/." %{buildroot}/

%files
/usr/share/chiakey
EOF
  rpmbuild -bb --quiet --define "_topdir $WORK/rpm" "$WORK/rpm/SPECS/chiakey-data.spec"
  cp "$WORK"/rpm/RPMS/noarch/chiakey-data-*.rpm "$OUT/chiakey-data_${VERSION}_noarch.rpm"
  echo "$OUT/chiakey-data_${VERSION}_noarch.rpm"
fi
