# 千秋輸入法 Linux 版（IBus）

給 Ubuntu 等使用 IBus 的 Linux 桌面用的智慧注音輸入法引擎 `ibus-engine-chiakey`，
使用與 macOS、Windows 相同的 `ChiaKeyCore`。架構見
[Docs/LinuxImplementation.md](../../../Docs/LinuxImplementation.md)。

## 安裝（.deb）

從 Releases（tag `linux-v<版本>`）下載符合你 Ubuntu 版本的 .deb：Ubuntu 24.04 用
`ibus-chiakey_<版本>_ubuntu24.04_amd64.deb`，22.04 用 `..._ubuntu22.04_amd64.deb`
（`lsb_release -rs` 可查版本）。.deb 依賴建置它的系統的 library 版本，所以兩版不能互換。
每次 push，GitHub Actions 的「Linux (IBus)」workflow 也會產出這兩個檔（artifact `ibus-chiakey-deb-ubuntu-*`）。

發布新版：把 `CMakeLists.txt` 的 `project(... VERSION x.y.z)` 改好並推上 `main`，到 Actions →
「Linux (IBus)」→ Run workflow，分支選 `main`、勾選 publish。workflow 建置、測試通過後會建立 tag
`linux-vx.y.z` 與 release 並附上 .deb；該版本已發布過時會停下，不會覆蓋。自己 push tag `linux-vx.y.z`
或在 GitHub 上建立 release 也可以，workflow 一樣會補上 .deb。

```sh
sudo apt install ./ibus-chiakey_2.0.0_ubuntu24.04_amd64.deb   # 換成你下載的檔名
ibus restart            # 或登出再登入
```

然後在「設定 → 鍵盤 → 輸入來源」按「+」，選「漢語（台灣）」→「千秋輸入法」。
用 Super+空白鍵 切換輸入來源。

## 使用

- 依鍵盤排列直接打注音（預設標準／大千）。空白鍵：一聲；組字中開候選字。Enter 送出。
- 候選字用選字鍵（預設 1–0）或滑鼠點選。
- 單按 Shift 切換中英。面板選單（輸入法圖示）有中英切換、暫停學習、聯想詞與「設定檔…」。
- 設定在 `~/.config/chiakey/chiakey.conf`，第一次啟動時寫入有註解的預設值。存檔後換一下輸入框就會套用，
  可改鍵盤排列（倚天、許氏等）、選字鍵、候選字橫排、標點寬度等。
- 學習記錄與使用者詞在 `~/.local/share/chiakey`。

## 從原始碼建置

```sh
sudo apt install cmake ninja-build pkg-config dpkg-dev \
  libibus-1.0-dev libssl-dev libcurl4-openssl-dev

# 詞庫（需要 gh CLI；或從 ChiaKey-Lexicon-V2 的 release 手動下載 bundled-package.env 指定的版本）
Scripts/fetch-lexicon-v2.sh /tmp/chiakey-lexicon

cmake -S ChiaKey-Source/Loaders/Linux-IBus -B build-linux -G Ninja \
  -DCHIAKEY_LEXICON_DIR=/tmp/chiakey-lexicon
cmake --build build-linux
(cd build-linux && cpack)          # 產生 .deb
# 或直接安裝：sudo cmake --install build-linux && ibus restart
```

預設安裝到 `/usr`，因為 ibus-daemon 只讀 `/usr/share/ibus/component`。

## 測試

```sh
# 不需要桌面：直接用 X keysym 驅動 Session
build-linux/chiakey_make_fixture_lexicon /tmp/fx
build-linux/chiakey_session_tests /tmp/fx/lexicon.db /tmp/fx-data fixture

# 經過真的 IBus：私有 D-Bus session + ibus-daemon，用 python3-gi 對 input context 打字
sudo apt install ibus dbus python3-gi gir1.2-ibus-1.0
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh build-linux               # 小型測試詞庫
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh build-linux /tmp/chiakey-lexicon
ChiaKey-Source/Loaders/Linux-IBus/Tests/run-ibus-e2e.sh --installed               # 測已安裝的套件
```
