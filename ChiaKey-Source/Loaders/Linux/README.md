# 千秋輸入法 Linux 版（IBus／Fcitx 5）

給 Ubuntu、Fedora 等 Linux 桌面用的智慧注音輸入法，有兩種：

- **IBus 版** `ibus-chiakey`：輸入法引擎 `ibus-engine-chiakey`。Ubuntu、Fedora 的 GNOME 預設就是 IBus。
- **Fcitx 5 版** `fcitx5-chiakey`：Fcitx 5 的輸入法外掛 `libchiakey.so`，給用 Fcitx 5 的桌面（常見於 KDE）。

兩種使用與 macOS、Windows 相同的 `ChiaKeyCore`，也共用同一套按鍵規則（`Source/Common`）、
設定檔與學習記錄。詞庫獨立成 `chiakey-data` 套件，兩種共用。架構見
[Docs/LinuxImplementation.md](../../../Docs/LinuxImplementation.md)。

## 安裝

從 Releases（tag `linux-v<版本>`）下載兩個檔：詞庫 `chiakey-data`，以及符合你的發行版與版本的程式
（`cat /etc/os-release` 可查）。程式依賴建置它的系統的 library 版本，所以各版本不能互換；
詞庫則是一個 `.deb` 給所有 Ubuntu、一個 `.rpm` 給所有 Fedora。

| 發行版 | 詞庫 | 程式 |
|---|---|---|
| Ubuntu 26.04 / 24.04 / 22.04 | `chiakey-data_<詞庫版本>_all.deb` | `ibus-chiakey_<版本>_ubuntu24.04_amd64.deb` 或 `fcitx5-chiakey_…` |
| Fedora 45 / 44 | `chiakey-data_<詞庫版本>_noarch.rpm` | `ibus-chiakey_<版本>_fedora45_x86_64.rpm` 或 `fcitx5-chiakey_…` |

### IBus 版

```sh
sudo apt install ./chiakey-data_*_all.deb ./ibus-chiakey_*_ubuntu24.04_amd64.deb      # Ubuntu
sudo dnf install ./chiakey-data_*_noarch.rpm ./ibus-chiakey_*_fedora45_x86_64.rpm     # Fedora
```

裝好後**登出再登入**。GNOME 上不要用 `ibus restart`：IBus 重開時 GNOME Shell 可能跟著出錯，
整個桌面工作階段被登出。然後在「設定 → 鍵盤 → 輸入來源」按「+」，選「漢語（台灣）」→「千秋輸入法」。
用 Super+空白鍵 切換輸入來源。

### Fcitx 5 版

```sh
# Ubuntu：一併裝好 GTK／Qt 模組、設定工具與 im-config（套件的 Recommends）
sudo apt install ./chiakey-data_*_all.deb ./fcitx5-chiakey_*_ubuntu24.04_amd64.deb
im-config -n fcitx5
# Fedora
sudo dnf install ./chiakey-data_*_noarch.rpm ./fcitx5-chiakey_*_fedora45_x86_64.rpm \
  fcitx5-gtk fcitx5-qt fcitx5-configtool fcitx5-autostart
```

裝好後**登出再登入**，開「Fcitx 設定」（`fcitx5-configtool`），在「輸入法」頁取消「只顯示目前語言」，
搜尋「千秋」加入清單。用 Ctrl+空白鍵 切換。GNOME 上建議裝 GNOME 擴充套件「Input Method Panel」
（kimpanel），候選字窗才會跟著游標。

每次 push，GitHub Actions 的「Linux」workflow 也會產出這些套件（artifact `chiakey-linux-<發行版>`）。

發布新版：把 `CMakeLists.txt` 的 `project(... VERSION x.y.z)` 改好並推上 `main`，到 Actions →
「Linux」→ Run workflow，分支選 `main`、勾選 publish。workflow 建置、測試通過後會建立 tag
`linux-vx.y.z` 與 release，附上所有套件與 `SHA256SUMS`。該版本已發布過時只補上還沒有的套件，不會覆蓋已發布的檔案。
自己 push tag `linux-vx.y.z` 或在 GitHub 上建立 release 也可以，workflow 一樣會補上套件。
這版改了什麼寫在 `Packaging/changes/<版本>.md`，會放進 release 說明。

## 注意事項

- **選對版本。** 程式依賴建置它的系統的 library 版本，裝錯版本 apt／dnf 會拒絕安裝。
- **從 2.0.x 升級：** 一起裝 `chiakey-data` 和新的 `ibus-chiakey` 就好，舊版內附的詞庫會交給 `chiakey-data`。
- **裝好後登出再登入，不要用 `ibus restart`。** 在 GNOME 上重開 IBus 可能讓整個桌面工作階段被登出，沒存檔的工作會不見。
- **密碼與 PIN 欄位會自動跳過輸入法**（和新酷音的做法相同）：按鍵直接交給程式，不顯示注音也不學習。
  這要靠程式告知「這是密碼欄位」；少數沒告知的程式裡，打密碼前請先切到英文。
- **Fcitx 5 版的 Shift：** 左 Shift 預設是 Fcitx 自己的「暫時切換輸入法」，會切到英文鍵盤再切回來；
  右 Shift 由千秋切換中英。要讓左 Shift 也交給千秋，到「Fcitx 設定 → 全域選項」把
  「Temporarily switch between first and current Input Method」這個快速鍵清空。
- **少數程式可能打不出中文。** 自帶 Qt 而沒附輸入法外掛的程式（例如用 pip 安裝的 PyQt5 程式）不會把按鍵交給任何輸入法。
- **少數 Ubuntu 22.04 電腦上，IBus 版的輸入法選單可能沒有中英切換、「暫停學習」「聯想詞」等項目，右上角圖示停在「千」**
  （乾淨安裝的 22.04 測試正常，原因還在查）。打字不受影響，單按 Shift 一樣能切中英；其他設定可以直接編輯
  `~/.config/chiakey/chiakey.conf`，改完切到別的視窗再切回來就會生效。
- **移除：** `sudo apt remove ibus-chiakey fcitx5-chiakey chiakey-data` 或
  `sudo dnf remove ibus-chiakey fcitx5-chiakey chiakey-data`，然後登出再登入。
  設定與學習記錄不會一起刪掉；要清除就刪 `~/.config/chiakey` 和 `~/.local/share/chiakey`。
- 這是以千秋輸入法原始碼建置的非官方 Linux 版，不是原作者發布的版本。

## 使用

- 依鍵盤排列直接打注音（預設標準／大千）。空白鍵：一聲；組字中開候選字。Enter 送出。
- 候選字用選字鍵（預設 1–0）或滑鼠點選；候選字窗的翻頁鈕也能用。
- 單按 Shift 切換中英（Fcitx 5 版見上面的說明）。面板選單（輸入法圖示）有中英切換、暫停學習、聯想詞與「設定檔…」。
- 設定在 `~/.config/chiakey/chiakey.conf`，第一次啟動時寫入有註解的預設值。存檔後換一下輸入框就會套用，
  可改鍵盤排列（倚天、許氏等）、選字鍵、候選字橫排、標點寬度等。
- 學習記錄與使用者詞在 `~/.local/share/chiakey`。

## 從原始碼建置

```sh
# Ubuntu
sudo apt install cmake ninja-build pkg-config dpkg-dev libgtest-dev \
  libibus-1.0-dev libglib2.0-dev libssl-dev libcurl4-openssl-dev \
  libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev fcitx5-modules-dev
# Fedora
sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config rpm-build gtest-devel \
  ibus-devel glib2-devel openssl-devel libcurl-devel fcitx5-devel

# 詞庫（需要 gh CLI；或從 ChiaKey-Lexicon-V2 的 release 手動下載 bundled-package.env 指定的版本）
Scripts/fetch-lexicon-v2.sh /tmp/chiakey-lexicon

cmake -S ChiaKey-Source/Loaders/Linux -B build-linux -G Ninja \
  -DCHIAKEY_LEXICON_DIR=/tmp/chiakey-lexicon
cmake --build build-linux
(cd build-linux && cpack)          # 程式：Ubuntu 產生 .deb，Fedora 產生 .rpm
ChiaKey-Source/Loaders/Linux/Packaging/make-data-package.sh build-linux build-linux   # 詞庫 chiakey-data
```

預設安裝到 `/usr`，因為 ibus-daemon 只讀 `/usr/share/ibus/component`，Fcitx 5 也只在自己的目錄找外掛。
只要其中一種就加 `-DCHIAKEY_IBUS=OFF` 或 `-DCHIAKEY_FCITX5=OFF`；不跑測試的話加
`-DCHIAKEY_LINUX_TESTS=OFF`，就不需要 GoogleTest。

## 測試

```sh
# 單元測試（GoogleTest，每個案例都是一個 ctest 測試）：Session、按鍵對應、UTF-8、設定檔與路徑
ctest --test-dir build-linux --output-on-failure
# 加上需要正式詞庫的案例
CHIAKEY_TEST_LEXICON_DB=/tmp/chiakey-lexicon/lexicon.db ctest --test-dir build-linux

# 經過真的 IBus：私有 D-Bus session + ibus-daemon，用 python3-gi 對 input context 打字
#   Ubuntu：sudo apt install ibus dbus python3-gi gir1.2-ibus-1.0
#   Fedora：sudo dnf install ibus dbus-daemon python3-gobject
ChiaKey-Source/Loaders/Linux/Tests/run-ibus-e2e.sh build-linux               # 小型測試詞庫
ChiaKey-Source/Loaders/Linux/Tests/run-ibus-e2e.sh build-linux /tmp/chiakey-lexicon
ChiaKey-Source/Loaders/Linux/Tests/run-ibus-e2e.sh --installed               # 測已安裝的套件

# 經過真的 Fcitx 5：私有 D-Bus session 裡的 fcitx5（只開 D-Bus 前端、鍵盤和千秋），
# 用 GTK／Qt 模組同一套 D-Bus 介面打字、選字、翻頁
#   Ubuntu：sudo apt install fcitx5 fcitx5-modules dbus python3-gi
#   Fedora：sudo dnf install fcitx5 dbus-daemon python3-gobject
ChiaKey-Source/Loaders/Linux/Tests/run-fcitx5-e2e.sh build-linux /tmp/chiakey-lexicon
ChiaKey-Source/Loaders/Linux/Tests/run-fcitx5-e2e.sh --installed

# CI 在每個發行版跑的完整流程：建置、單元測試、兩種 e2e、打包、安裝、再跑一次兩種 e2e
ChiaKey-Source/Loaders/Linux/Packaging/ci-build-and-test.sh build-linux /tmp/chiakey-lexicon
```
