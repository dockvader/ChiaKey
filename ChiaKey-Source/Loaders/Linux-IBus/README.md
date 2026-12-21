# 千秋輸入法 Linux 版（IBus）

給 Ubuntu、Fedora 等使用 IBus 的 Linux 桌面用的智慧注音輸入法引擎 `ibus-engine-chiakey`，
使用與 macOS、Windows 相同的 `ChiaKeyCore`。架構見
[Docs/LinuxImplementation.md](../../../Docs/LinuxImplementation.md)。

## 安裝

從 Releases（tag `linux-v<版本>`）下載符合你的發行版與版本的套件（`cat /etc/os-release` 可查）。
套件依賴建置它的系統的 library 版本，所以各版本不能互換：

| 發行版 | 檔案 | 安裝 |
|---|---|---|
| Ubuntu 26.04 / 24.04 / 22.04 | `ibus-chiakey_<版本>_ubuntu26.04_amd64.deb` 等 | `sudo apt install ./<檔名>` |
| Fedora 45 / 44 | `ibus-chiakey_<版本>_fedora45_x86_64.rpm` 等 | `sudo dnf install ./<檔名>` |

裝好後**登出再登入**。GNOME 上不要用 `ibus restart`：IBus 重開時 GNOME Shell 可能跟著出錯，
整個桌面工作階段被登出。然後在「設定 → 鍵盤 → 輸入來源」按「+」，選「漢語（台灣）」→「千秋輸入法」。
用 Super+空白鍵 切換輸入來源。

每次 push，GitHub Actions 的「Linux (IBus)」workflow 也會產出這些套件（artifact `ibus-chiakey-<發行版>`）。

發布新版：把 `CMakeLists.txt` 的 `project(... VERSION x.y.z)` 改好並推上 `main`，到 Actions →
「Linux (IBus)」→ Run workflow，分支選 `main`、勾選 publish。workflow 建置、測試通過後會建立 tag
`linux-vx.y.z` 與 release 並附上所有套件。該版本已發布過時只補上還沒有的發行版套件，不會覆蓋已發布的檔案。
自己 push tag `linux-vx.y.z` 或在 GitHub 上建立 release 也可以，workflow 一樣會補上套件。

## 使用

- 依鍵盤排列直接打注音（預設標準／大千）。空白鍵：一聲；組字中開候選字。Enter 送出。
- 候選字用選字鍵（預設 1–0）或滑鼠點選。
- 單按 Shift 切換中英。面板選單（輸入法圖示）有中英切換、暫停學習、聯想詞與「設定檔…」。
- 設定在 `~/.config/chiakey/chiakey.conf`，第一次啟動時寫入有註解的預設值。存檔後換一下輸入框就會套用，
  可改鍵盤排列（倚天、許氏等）、選字鍵、候選字橫排、標點寬度等。
- 學習記錄與使用者詞在 `~/.local/share/chiakey`。

## 從原始碼建置

```sh
# Ubuntu
sudo apt install cmake ninja-build pkg-config dpkg-dev libgtest-dev \
  libibus-1.0-dev libglib2.0-dev libssl-dev libcurl4-openssl-dev
# Fedora
sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config rpm-build gtest-devel \
  ibus-devel glib2-devel openssl-devel libcurl-devel

# 詞庫（需要 gh CLI；或從 ChiaKey-Lexicon-V2 的 release 手動下載 bundled-package.env 指定的版本）
Scripts/fetch-lexicon-v2.sh /tmp/chiakey-lexicon

cmake -S ChiaKey-Source/Loaders/Linux-IBus -B build-linux -G Ninja \
  -DCHIAKEY_LEXICON_DIR=/tmp/chiakey-lexicon
cmake --build build-linux
(cd build-linux && cpack)          # Ubuntu 產生 .deb，Fedora 產生 .rpm
```

預設安裝到 `/usr`，因為 ibus-daemon 只讀 `/usr/share/ibus/component`。
不跑測試的話加 `-DCHIAKEY_IBUS_TESTS=OFF`，就不需要 GoogleTest。

## 測試

```sh
# 單元測試（GoogleTest，每個案例都是一個 ctest 測試）：Session、按鍵對應、UTF-8、設定檔與路徑
ctest --test-dir build-linux --output-on-failure
# 加上需要正式詞庫的案例
CHIAKEY_TEST_LEXICON_DB=/tmp/chiakey-lexicon/lexicon.db ctest --test-dir build-linux

# 經過真的 IBus：私有 D-Bus session + ibus-daemon，用 python3-gi 對 input context 打字
#   Ubuntu：sudo apt install ibus dbus python3-gi gir1.2-ibus-1.0
#   Fedora：sudo dnf install ibus dbus-daemon python3-gobject
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh build-linux               # 小型測試詞庫
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh build-linux /tmp/chiakey-lexicon
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh --installed               # 測已安裝的套件

# CI 在每個發行版跑的完整流程：建置、單元測試、e2e、打包、安裝、再跑一次 e2e
ChiaKey-Source/Loaders/Linux-IBus/Packaging/ci-build-and-test.sh build-linux /tmp/chiakey-lexicon
```
