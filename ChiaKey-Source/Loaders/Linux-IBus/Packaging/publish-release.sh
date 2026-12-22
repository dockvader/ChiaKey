#!/usr/bin/env bash
# Publishes the packages in DIST (.deb and .rpm) as a GitHub release; run by
# .github/workflows/linux.yml from the repository's root, with gh signed in.
# Usage: publish-release.sh DIST
#
# - A pushed linux-v<version> tag names the release. A manual run
#   (workflow_dispatch) takes the version from CMakeLists.txt and tags the
#   commit it built.
# - The tag must name the version the packages were built as.
# - A release made by hand on GitHub gets the packages attached.
# - A manual run of a version already released only adds packages for
#   distributions the release lacks; it never replaces a published one.
set -euo pipefail

DIST="$1"
HOST=ChiaKey-Source/Loaders/Linux-IBus
REPO=(--repo "$GITHUB_REPOSITORY")

if [[ "${GITHUB_REF:-}" == refs/tags/linux-v* ]]; then
  TAG="$GITHUB_REF_NAME"
else
  TAG="linux-v$(sed -n 's/^project(ibus_chiakey VERSION \([0-9][0-9.]*\).*/\1/p' "$HOST/CMakeLists.txt")"
fi
version="${TAG#linux-v}"
manual=0
[[ "${GITHUB_EVENT_NAME:-}" == workflow_dispatch ]] && manual=1

shopt -s nullglob
built=("$DIST"/ibus-chiakey_"$version"_*.deb "$DIST"/ibus-chiakey_"$version"_*.rpm)
if [[ ${#built[@]} -eq 0 ]]; then
  echo "no ibus-chiakey_${version}_* package: the tag does not match the project version" >&2
  ls "$DIST" >&2
  exit 1
fi

# ubuntu24.04 -> Ubuntu 24.04, fedora45 -> Fedora 45
distro_of() {
  local name="${1##*/}" token family number
  token="${name#ibus-chiakey_"${version}"_}"
  token="${token%%_*}"
  family="${token%%[0-9]*}"
  number="${token#"$family"}"
  echo "${family^} ${number}"
}

title="千秋輸入法 Linux（IBus）${version}"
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
  # the notes list every package on the release: the ones kept and the ones added
  mkdir -p "$DIST/kept"
  gh release download "$TAG" "${REPO[@]}" --dir "$DIST/kept" --skip-existing \
    --pattern "ibus-chiakey_${version}_*"
  packages=()
  for f in "$DIST"/kept/ibus-chiakey_"$version"_*.deb "$DIST"/kept/ibus-chiakey_"$version"_*.rpm; do
    packages+=("$f")
  done
elif [[ $exists -eq 1 ]]; then
  # made by hand on GitHub along with its tag: fill it in
  gh release upload "$TAG" "${built[@]}" "${REPO[@]}" --clobber
  packages=("${built[@]}")
else
  packages=("${built[@]}")
fi

# --- notes: newest release of each distribution first ---------------------------
lexicon="$(sed -n 's/^LEXICON_V2_TAG=//p' Packaging/LexiconV2/bundled-package.env)"
listing="$(for f in "${packages[@]}"; do
  d="$(distro_of "$f")"
  case "$f" in
    *.deb) command="sudo apt install ./${f##*/}" ;;
    *.rpm) command="sudo dnf install ./${f##*/}" ;;
  esac
  printf '%s\t- %s：`%s`\n' "$d" "$d" "$command"
done | sort -t$'\t' -k1,1 -V -r | cut -f2)"
sums="$(for f in "${packages[@]}"; do
  printf -- '- `%s`：`%s`\n' "${f##*/}" "$(sha256sum "$f" | cut -d' ' -f1)"
done | sort)"

# what changed in this version, from Packaging/changes/<version>.md when there is one
changes_file="$HOST/Packaging/changes/$version.md"
changes=""
if [ -f "$changes_file" ]; then
  changes="## 這版更新"$'\n\n'"$(cat "$changes_file")"$'\n\n'
fi

cat > "$DIST/notes.md" <<NOTES
千秋輸入法的 Linux 版：IBus 輸入法引擎，給 Ubuntu、Fedora 等使用 IBus 的桌面。內附詞庫 ${lexicon}。

這是以[千秋輸入法](https://github.com/chiakich/ChiaKey)原始碼建置的非官方 Linux 版，不是原作者發布的版本。

${changes}## 安裝

下載符合你的發行版與版本的套件（\`cat /etc/os-release\` 可查），各版本不能互換：

${listing}

1. 安裝上面對應的套件。
2. **登出再登入**。
3. 到「設定 → 鍵盤 → 輸入來源」按「+」，選「漢語（台灣）」→「千秋輸入法」。
4. 用 Super+空白鍵 切換到千秋輸入法。單按 Shift 切換中英。

## 注意事項

- **選對版本。** 套件依賴建置它的系統的 library 版本，裝錯版本 apt／dnf 會拒絕安裝（例如 24.04 的套件裝不進 22.04）。
- **裝好後用登出再登入，不要用 \`ibus restart\`。** 在 GNOME 上重開 IBus 可能讓整個桌面工作階段被登出，沒存檔的工作會不見。
- **密碼與 PIN 欄位會自動跳過輸入法**，按鍵直接交給程式，不顯示注音也不學習。這要靠程式告知「這是密碼欄位」；少數沒告知的程式裡，打密碼前請先按 Shift 切到英文。
- **只支援 IBus。** Ubuntu、Fedora 的 GNOME 預設就是 IBus；改用 Fcitx 5 的桌面（常見於 KDE）不適用。
- **少數程式可能打不出中文。** 自帶 Qt 而沒附 IBus 外掛的程式（例如用 pip 安裝的 PyQt5 程式）不會把按鍵交給任何輸入法，這不是千秋的問題。
- **少數 Ubuntu 22.04 電腦上，輸入法選單可能沒有中英切換、「暫停學習」「聯想詞」等項目，右上角圖示停在「千」**（乾淨安裝的 22.04 測試正常，原因還在查）。 打字不受影響，單按 Shift 一樣能切中英；其他設定可以直接編輯 \`~/.config/chiakey/chiakey.conf\`，改完切到別的視窗再切回來就會生效。
- **套件約 120–145 MB**，大部分是內附的詞庫。

## 設定與資料

- 設定檔：\`~/.config/chiakey/chiakey.conf\`（鍵盤排列、選字鍵、候選字橫排、標點寬度、暫停學習、聯想詞等，每項都有中文說明）。存檔後點一下輸入框就套用。
- 學習記錄與使用者詞：\`~/.local/share/chiakey\`，只有你的帳號讀得到。
- 完全在本機處理，沒有任何網路連線，打的字不會上傳。

## 移除

- Ubuntu：\`sudo apt remove ibus-chiakey\`；Fedora：\`sudo dnf remove ibus-chiakey\`，然後登出再登入。
- 移除套件不會刪掉你的設定與學習記錄；要一併清除，刪掉 \`~/.config/chiakey\` 和 \`~/.local/share/chiakey\`。

說明文件：[ChiaKey-Source/Loaders/Linux-IBus/README.md](https://github.com/${GITHUB_REPOSITORY}/blob/${TAG}/ChiaKey-Source/Loaders/Linux-IBus/README.md)

## SHA-256

下載後可用 \`sha256sum <檔名>\` 確認檔案完整：

${sums}
NOTES

if [[ $exists -eq 1 ]]; then
  gh release edit "$TAG" "${REPO[@]}" --title "$title" --notes-file "$DIST/notes.md"
elif [[ $manual -eq 1 ]]; then
  # creates the tag on the commit that was built and tested
  gh release create "$TAG" "${packages[@]}" "${REPO[@]}" --target "$GITHUB_SHA" \
    --title "$title" --notes-file "$DIST/notes.md"
else
  gh release create "$TAG" "${packages[@]}" "${REPO[@]}" \
    --title "$title" --notes-file "$DIST/notes.md" --verify-tag
fi
