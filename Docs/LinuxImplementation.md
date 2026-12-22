# Linux（IBus／Fcitx 5）實作說明

最後更新：2026-12-22

Linux 版放在 `ChiaKey-Source/Loaders/Linux`，有兩個 host，共用同一套按鍵規則與設定：

- IBus 輸入法引擎 `ibus-engine-chiakey`：Ubuntu、Fedora 的 GNOME 預設輸入法框架。
- Fcitx 5 輸入法外掛 `libchiakey.so`：給用 Fcitx 5 的桌面（常見於 KDE）。

以 CMake 建置；CPack 在 Debian／Ubuntu 打包成 .deb、在 Fedora 打包成 .rpm，詞庫另外打包成兩者共用的
`chiakey-data`。

## 架構

```text
ibus-daemon                                   fcitx5
  -> ibus-engine-chiakey (IBusFactory)          -> libchiakey.so (AddonFactory)
  -> ChiaKeyIBusEngine (每個 input context 一個)  -> Fcitx5Engine + Fcitx5State（每個 input context 一個）
        \                                        /
         Source/Common：Host（每個行程一個 Runtime、設定、中英狀態）
                        Session（按鍵轉換與顯示邏輯，不依賴框架；按鍵對應在 KeyMapping）
  -> ChiaKeyCore (Runtime / Engine) -> OVIMMandarin -> Formosa + Manjusri + SQLite 詞庫
```

- `Source/Common` 不依賴任何輸入法框架：`Host` 開詞庫、讀寫設定檔、記錄中英狀態，
  `Session` 管一個 input context 的 `ChiaKey::Engine`。兩個 host 只把框架的事件轉給它們，
  再把 `Session::display()` 畫出來。
- 每個行程一個 `ChiaKey::Runtime`，每個 input context 一個 `ChiaKey::Engine`（`ChiaKeyCore.h` 的要求）。
- `Session` 把 X keysym 與 X／IBus modifier 轉成 `ChiaKey::KeyEvent`，規則與 Windows 版相同：
  沒有組字時，編輯鍵（Enter、Backspace、方向鍵等）、Ctrl/Alt 組合鍵與數字鍵盤交給 app；
  組字中被引擎拒絕的可列印字元，先送出組字再輸入該字，不插進組字中間。
  Fcitx 的 key state 與 X 相同，只有 Super（Mod4 或 GTK 的虛擬 Super）與放開鍵要轉換。
- 焦點欄位是密碼或 PIN 時（IBus content type；Fcitx 的 `CapabilityFlag::Password`），
  所有按鍵直接交給程式，不進引擎，也就不顯示注音、不學習；進入這種欄位時先送出組字。做法與 ibus-chewing 相同。
- 單按 Shift（放開時判斷）切換中英；Shift+Tab 補全手勢的 Shift 放開交給引擎（`wantsShiftRelease`）。
  中英狀態整個行程共用。Fcitx 預設把單按左 Shift 當作自己的「暫時切換輸入法」，在外掛之前就處理掉，
  所以 Fcitx 版的左 Shift 會切到英文鍵盤，右 Shift 才是千秋自己的切換。
- IBus 的顯示：`committedText` 用 `commit_text`，組字（注音插在游標處）用 preedit，選取區段加底色；
  模式為 `IBUS_ENGINE_PREEDIT_COMMIT`，焦點移開時由 client 送出畫面上的組字。
  候選字放進 `IBusLookupTable`，頁大小與標籤來自選字鍵；點選時以「目前頁 × 每頁數 + 頁內索引」換成
  `selectCandidate` 的絕對索引。
- Fcitx 5 的顯示：組字在 app 支援時用 client preedit，否則畫在 Fcitx 的視窗；候選字只放目前這一頁
  （`CandidatePage`），翻頁鈕與游標移動送 PageUp／PageDown／上下鍵給引擎，讓引擎自己管頁數。
  焦點移開時，若 client 不會自己送出 preedit（沒有 `ClientUnfocusCommit`）就由外掛送出組字；
  切換到別的輸入法時也送出組字。外掛只匯出 Fcitx 要的進入點，靜態連結的 core 與 SQLite 不會和行程裡的其他副本互相綁定。

## 設定與資料

- `~/.config/chiakey/chiakey.conf`（GKeyFile）存 host 的設定，第一次啟動時寫入帶註解的預設值；
  focus in（Fcitx：activate）時檢查 mtime，有改就重新套用（`Runtime::setConfig`），不必重開輸入法。兩個 host 共用。
- 選單：中英切換、暫停學習、聯想詞（寫回設定檔）、開啟設定檔（`xdg-open`）。
  IBus 在 focus in、enable 與 reset 時都會把屬性送給面板（同 ibus-chewing），面板漏收一次還有下一次；
  Fcitx 是 status area 的 action，另以 sub mode 標示「中／英」。
- 學習記錄與使用者詞：`~/.local/share/chiakey`（`RuntimePaths::writablePath`）。
- 詞庫：`chiakey-data` 套件裝在 `/usr/share/chiakey/LexiconV2`，以 `lexiconDatabasePath` 載入。
  開發與測試可用環境變數 `CHIAKEY_LEXICON_DB` 指定別的 `lexicon.db`。

## Core 的建置

Linux 上 core 不需改動：ECDSA verifier 用 OpenSSL，下載器用 libcurl（host 沒用到下載器，
但 core 的 CMake 在設定時就需要 libcurl 的開發套件）。core 以 `EXCLUDE_FROM_ALL` 加入，只建
`chiakey_core` 與相依的 library，以 position-independent code 編譯，讓 Fcitx 外掛（shared library）能連結。

## 已知限制

- 沒有 app 內的詞庫更新、圖形設定程式、詞彙編輯器與符號表面板。

## 套件

- 程式：每個發行版版本各自建置 `ibus-chiakey` 與 `fcitx5-chiakey`，檔名帶發行版與版本
  （如 `ibus-chiakey_2.1.0_ubuntu22.04_amd64.deb`、`fcitx5-chiakey_2.1.0_fedora45_x86_64.rpm`），因為它們依賴
  建置它的系統的 library 版本。.deb 的依賴由 `dpkg-shlibdeps` 算出，.rpm 的由 rpm 自己掃描（AUTOREQ）。
  `fcitx5-chiakey` 的 .deb 推薦（Recommends）Fcitx 的 GTK／Qt 模組、設定工具與 im-config。
- 詞庫：`Packaging/make-data-package.sh` 產生 `chiakey-data`（.deb `all`、.rpm `noarch`），版本是詞庫的
  tag（`Packaging/LexiconV2/bundled-package.env`），不跟程式版本走：詞庫沒變的版本，使用者只要更新約 1 MB 的程式。
  兩個程式套件依賴 `chiakey-data (>= 詞庫版本)`。2.0.x 的 `ibus-chiakey` 自己帶詞庫，所以 .deb 用
  `Replaces`／`Breaks`、.rpm 用 `Conflicts` 讓舊版在同一次安裝裡升級、交出檔案。
- CI 目前建置 Ubuntu 22.04、24.04、26.04 與 Fedora 44、45；GitHub 預計 2027-04-17 停止支援 Ubuntu 22.04
  的 runner，之後 22.04 要改在容器裡建置。release 另附 `SHA256SUMS`。

## 驗證

- 單元測試（GoogleTest，`Tests/Unit/`，`gtest_discover_tests` 讓每個案例都是一個 ctest 測試）：
  - `Utf8Test`、`KeyMappingTest`：UTF-8 輔助函式與 X keysym／modifier 的對應。
  - `SessionTest`：在小型測試詞庫上驅動 `Session`，涵蓋組字、注音在游標處、候選字（含 BMP 以外的字、
    選字鍵、頁內點選）、哪些鍵交給 app、Shift 切換中英、切換時送出組字、密碼欄位、沒有引擎時的行為，
    以及開啟／暫停學習時選字有沒有寫進學習資料庫。
  - `HostConfigTest`：設定檔的預設值與帶註解的範本、每個設定的讀取、錯誤值退回預設、存檔保留使用者的註解、
    資料夾權限與環境變數覆寫的路徑。
  - `RealLexiconTest`：設定 `CHIAKEY_TEST_LEXICON_DB` 時，用正式詞庫測常用詞與多頁候選字的翻頁點選。
- `Tests/run-ibus-e2e.sh`：在私有 D-Bus session 起 `ibus-daemon`，由 component 檔啟動引擎，
  用 python3-gi 對 input context 打字並檢查 commit、preedit、lookup table、Shift 與密碼欄位；
  `--installed` 測已安裝在 `/usr` 的套件。
- `Tests/run-fcitx5-e2e.sh`：在私有 D-Bus session 起只開 D-Bus 前端、鍵盤與千秋的 `fcitx5`，
  透過 GTK／Qt 模組用的同一套 D-Bus 介面（`org.fcitx.Fcitx.InputContext1`）打字，檢查 commit、
  preedit、候選字與標籤、點選候選字與翻頁鈕（Fcitx 5.1 起才有這兩個 D-Bus 方法）、左右 Shift、
  密碼欄位與焦點移開時送出組字；`--installed` 測已安裝的套件。
- CI（`.github/workflows/linux.yml`）在每個發行版跑 `Packaging/ci-build-and-test.sh`：建置、
  單元測試（含正式詞庫案例）、兩種 e2e、打包三個套件、安裝、再對安裝好的套件跑兩種 e2e。
