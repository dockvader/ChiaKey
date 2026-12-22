#!/usr/bin/env bash
# Publishes the packages in DIST as a GitHub release; run by
# .github/workflows/linux.yml from the repository's root, with gh signed in.
# DIST holds, for each distribution release, ibus-chiakey_<version>_<distro>_*
# and fcitx5-chiakey_<version>_<distro>_*, and the chiakey-data package of
# each family (Packaging/make-data-package.sh).
# Usage: publish-release.sh DIST
#
# - A pushed linux-v<version> tag names the release. A manual run
#   (workflow_dispatch) takes the version from CMakeLists.txt and tags the
#   commit it built.
# - The tag must name the version the packages were built as.
# - A release made by hand on GitHub gets the packages attached.
# - A manual run of a version already released only adds packages the
#   release lacks; it never replaces a published one.
# - SHA256SUMS lists every package on the release.
set -euo pipefail

DIST="$1"
HOST=ChiaKey-Source/Loaders/Linux
REPO=(--repo "$GITHUB_REPOSITORY")

if [[ "${GITHUB_REF:-}" == refs/tags/linux-v* ]]; then
  TAG="$GITHUB_REF_NAME"
else
  TAG="linux-v$(sed -n 's/^project(chiakey_linux VERSION \([0-9][0-9.]*\).*/\1/p' "$HOST/CMakeLists.txt")"
fi
version="${TAG#linux-v}"
manual=0
[[ "${GITHUB_EVENT_NAME:-}" == workflow_dispatch ]] && manual=1

shopt -s nullglob
patterns=("ibus-chiakey_${version}_*" "fcitx5-chiakey_${version}_*" "chiakey-data_*")
built=()
for pattern in "${patterns[@]}"; do
  for f in "$DIST"/$pattern; do
    [[ "$f" == *.deb || "$f" == *.rpm ]] && built+=("$f")
  done
done
programs=("$DIST"/ibus-chiakey_"$version"_* "$DIST"/fcitx5-chiakey_"$version"_*)
if [[ ${#programs[@]} -eq 0 ]]; then
  echo "no ibus-chiakey_${version}_* or fcitx5-chiakey_${version}_* package:" \
    "the tag does not match the project version" >&2
  ls "$DIST" >&2
  exit 1
fi

# every package must open: a broken one is never published
broken=0
for f in "${built[@]}"; do
  case "$f" in
    *.deb) dpkg-deb --fsys-tarfile "$f" | tar -t >/dev/null 2>&1 || { echo "broken package: ${f##*/}" >&2; broken=1; } ;;
    *.rpm) rpm -K --nosignature "$f" >/dev/null 2>&1 || { echo "broken package: ${f##*/}" >&2; broken=1; } ;;
  esac
done
[[ $broken -eq 0 ]] || exit 1
data=("$DIST"/chiakey-data_*.deb)
[[ ${#data[@]} -le 1 ]] || { echo "more than one chiakey-data .deb: ${data[*]##*/}" >&2; exit 1; }
data=("$DIST"/chiakey-data_*.rpm)
[[ ${#data[@]} -le 1 ]] || { echo "more than one chiakey-data .rpm: ${data[*]##*/}" >&2; exit 1; }

title="千秋輸入法 Linux ${version}（IBus／Fcitx 5）"
exists=0
attached=""
if gh release view "$TAG" "${REPO[@]}" >/dev/null 2>&1; then
  exists=1
  attached="$(gh release view "$TAG" "${REPO[@]}" --json assets -q '.assets[].name')"
fi

if [[ $exists -eq 1 && $manual -eq 1 ]]; then
  new=()
  for f in "${built[@]}"; do grep -qxF "${f##*/}" <<< "$attached" || new+=("$f"); done
  if [[ ${#new[@]} -eq 0 ]]; then
    echo "$TAG is already released with every package: raise the version in $HOST/CMakeLists.txt first" >&2
    exit 1
  fi
  echo "adding to $TAG: ${new[*]##*/}"
  gh release upload "$TAG" "${new[@]}" "${REPO[@]}"
  # the notes and SHA256SUMS list every package on the release: the ones
  # kept and the ones added
  mkdir -p "$DIST/kept"
  for pattern in "${patterns[@]}"; do
    gh release download "$TAG" "${REPO[@]}" --dir "$DIST/kept" --skip-existing --pattern "$pattern" || true
  done
  packages=("$DIST"/kept/*.deb "$DIST"/kept/*.rpm)
elif [[ $exists -eq 1 ]]; then
  # made by hand on GitHub along with its tag: fill it in
  gh release upload "$TAG" "${built[@]}" "${REPO[@]}" --clobber
  packages=("${built[@]}")
else
  packages=("${built[@]}")
fi

# --- SHA256SUMS ----------------------------------------------------------------
(cd "$(dirname "${packages[0]}")" && sha256sum "${packages[@]##*/}") | sort -k2 > "$DIST/SHA256SUMS"

# --- notes ------------------------------------------------------------------------

# ubuntu24.04 -> Ubuntu 24.04, fedora45 -> Fedora 45
distro_of() {
  local name="${1##*/}" token family number
  token="${name#*_"${version}"_}"
  token="${token%%_*}"
  family="${token%%[0-9]*}"
  number="${token#"$family"}"
  echo "${family^} ${number}"
}

data_deb=""
data_rpm=""
for f in "${packages[@]}"; do
  case "${f##*/}" in
    chiakey-data_*.deb) data_deb="${f##*/}" ;;
    chiakey-data_*.rpm) data_rpm="${f##*/}" ;;
  esac
done

# One line per distribution release, newest first: the install command with
# the data package. FRAMEWORK is ibus or fcitx5; EXTRA_DNF goes after the
# packages on Fedora.
install_lines() {
  local framework="$1" extra_dnf="$2" f d command
  for f in "${packages[@]}"; do
    [[ "${f##*/}" == "${framework}-chiakey_${version}_"* ]] || continue
    d="$(distro_of "$f")"
    case "$f" in
      *.deb) command="sudo apt install ./${data_deb} ./${f##*/}" ;;
      *.rpm) command="sudo dnf install ./${data_rpm} ./${f##*/}${extra_dnf}" ;;
    esac
    printf '%s\t- %s：`%s`\n' "$d" "$d" "$command"
  done | sort -t$'\t' -k1,1 -V -r | cut -f2
}
ibus_lines="$(install_lines ibus "")"
fcitx_lines="$(install_lines fcitx5 " fcitx5-gtk fcitx5-qt fcitx5-configtool fcitx5-autostart")"

lexicon="$(sed -n 's/^LEXICON_V2_TAG=//p' Packaging/LexiconV2/bundled-package.env)"
sums="$(sed 's/^\([0-9a-f]*\)  \(.*\)$/- `\2`：`\1`/' "$DIST/SHA256SUMS")"

# what changed in this version, from Packaging/changes/<version>.md when there is one
changes_file="$HOST/Packaging/changes/$version.md"
changes=""
if [[ -f "$changes_file" ]]; then
  changes="## 這版更新"$'\n\n'"$(cat "$changes_file")"$'\n\n'
fi

ibus_section=""
if [[ -n "$ibus_lines" ]]; then
  ibus_section="$(cat <<SECTION
## 安裝：IBus 版

每台電腦要裝兩個檔：詞庫 \`chiakey-data\` 和符合你系統版本的 \`ibus-chiakey\`（\`cat /etc/os-release\` 可查版本）。兩個檔放在同一個資料夾，在那裡開終端機執行：

${ibus_lines}

1. 執行上面對應的指令。
2. **登出再登入**。
3. 到「設定 → 鍵盤 → 輸入來源」按「+」，選「漢語（台灣）」→「千秋輸入法」。
4. 用 Super+空白鍵 切換到千秋輸入法。單按 Shift 切換中英。
SECTION
)"$'\n\n'
fi

fcitx_section=""
if [[ -n "$fcitx_lines" ]]; then
  fcitx_section="$(cat <<SECTION
## 安裝：Fcitx 5 版

一樣是詞庫 \`chiakey-data\` 加上符合系統版本的 \`fcitx5-chiakey\`。Ubuntu 會一併裝好 Fcitx 5 給 GTK／Qt 程式用的模組、設定工具和 im-config；Fedora 的指令裡已經列出這些：

${fcitx_lines}

1. 執行上面對應的指令。
2. 把系統的輸入法框架換成 Fcitx 5：Ubuntu 執行 \`im-config -n fcitx5\`；Fedora 由上面的 \`fcitx5-autostart\` 處理。
3. **登出再登入**。
4. 開「Fcitx 設定」（\`fcitx5-configtool\`），在「輸入法」頁取消「只顯示目前語言」，搜尋「千秋」，把「千秋輸入法」加到左邊的清單。
5. 用 Ctrl+空白鍵 切換到千秋輸入法。
SECTION
)"$'\n\n'
fi

cat > "$DIST/notes.md" <<NOTES
千秋輸入法的 Linux 版，有 IBus 和 Fcitx 5 兩種，給 Ubuntu、Fedora 等桌面。詞庫 ${lexicon}。

這是以[千秋輸入法](https://github.com/chiakich/ChiaKey)原始碼建置的非官方 Linux 版，不是原作者發布的版本。

${changes}## 選 IBus 還是 Fcitx 5

- **不確定就選 IBus 版。** Ubuntu、Fedora 的 GNOME 桌面預設就是 IBus，裝好就能用。
- **已經在用 Fcitx 5**（常見於 KDE，或之前裝過其他 Fcitx 輸入法）就選 Fcitx 5 版。
- 兩種可以同時裝，設定檔和學習記錄共用；實際用哪一種，看系統現在用的是哪個輸入法框架。

${ibus_section}${fcitx_section}## 注意事項

- **選對版本。** 程式依賴建置它的系統的 library 版本，裝錯版本 apt／dnf 會拒絕安裝（例如 24.04 的套件裝不進 22.04）。詞庫 \`chiakey-data\` 則是同一個檔適用所有 Ubuntu（.deb）或所有 Fedora（.rpm）。
- **從 2.0.x 升級：** 照上面的指令一起裝 \`chiakey-data\` 和新的 \`ibus-chiakey\` 就好，舊版內附的詞庫會自動交給 \`chiakey-data\`。
- **之後更新比較省流量。** 詞庫約 100 MB，程式只有約 1 MB；詞庫沒變的版本只要下載程式，詞庫已經裝過就不用再裝。
- **裝好後用登出再登入，不要用 \`ibus restart\`。** 在 GNOME 上重開 IBus 可能讓整個桌面工作階段被登出，沒存檔的工作會不見。
- **密碼與 PIN 欄位會自動跳過輸入法**，按鍵直接交給程式，不顯示注音也不學習。這要靠程式告知「這是密碼欄位」；少數沒告知的程式裡，打密碼前請先切到英文。
- **Fcitx 5 版的 Shift：** 左 Shift 預設是 Fcitx 自己的「暫時切換輸入法」，按一下會切到英文鍵盤、再按一下回來；右 Shift 由千秋切換中英。要讓左 Shift 也交給千秋，到「Fcitx 設定 → 全域選項」把「Temporarily switch between first and current Input Method」這個快速鍵清空。
- **GNOME 上用 Fcitx 5**：候選字窗要跟著游標，建議安裝 GNOME 擴充套件「Input Method Panel」（kimpanel）。
- **少數程式可能打不出中文。** 自帶 Qt 而沒附輸入法外掛的程式（例如用 pip 安裝的 PyQt5 程式）不會把按鍵交給任何輸入法，這不是千秋的問題。
- **裝好後輸入法選單沒有中英切換、「暫停學習」等項目，或圖示停在「千」？** 打字不受影響；登出再登入或重開機一次，選單就會出現。

## 設定與資料

- 設定檔：\`~/.config/chiakey/chiakey.conf\`（鍵盤排列、選字鍵、候選字橫排、標點寬度、暫停學習、聯想詞等，每項都有中文說明）。存檔後點一下輸入框就套用。IBus 版和 Fcitx 5 版共用。
- 學習記錄與使用者詞：\`~/.local/share/chiakey\`，只有你的帳號讀得到。
- 完全在本機處理，沒有任何網路連線，打的字不會上傳。

## 移除

- Ubuntu：\`sudo apt remove ibus-chiakey fcitx5-chiakey chiakey-data\`；Fedora：\`sudo dnf remove ibus-chiakey fcitx5-chiakey chiakey-data\`，然後登出再登入。
- 移除套件不會刪掉你的設定與學習記錄；要一併清除，刪掉 \`~/.config/chiakey\` 和 \`~/.local/share/chiakey\`。

說明文件：[ChiaKey-Source/Loaders/Linux/README.md](https://github.com/${GITHUB_REPOSITORY}/blob/${TAG}/ChiaKey-Source/Loaders/Linux/README.md)

## SHA-256

把 \`SHA256SUMS\` 和套件下載到同一個資料夾，執行 \`sha256sum -c SHA256SUMS --ignore-missing\`，每個下載的檔都顯示 OK 就是完整的：

${sums}
NOTES

if [[ $exists -eq 1 ]]; then
  gh release upload "$TAG" "$DIST/SHA256SUMS" "${REPO[@]}" --clobber
  gh release edit "$TAG" "${REPO[@]}" --title "$title" --notes-file "$DIST/notes.md"
elif [[ $manual -eq 1 ]]; then
  # creates the tag on the commit that was built and tested
  gh release create "$TAG" "${packages[@]}" "$DIST/SHA256SUMS" "${REPO[@]}" --target "$GITHUB_SHA" \
    --title "$title" --notes-file "$DIST/notes.md"
else
  gh release create "$TAG" "${packages[@]}" "$DIST/SHA256SUMS" "${REPO[@]}" \
    --title "$title" --notes-file "$DIST/notes.md" --verify-tag
fi
