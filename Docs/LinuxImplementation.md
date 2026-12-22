# Linux（IBus）實作說明

最後更新：2026-12-22

Linux 版放在 `ChiaKey-Source/Loaders/Linux-IBus`，是 IBus 輸入法引擎 `ibus-engine-chiakey`，
以 CMake 建置，CPack 在 Debian／Ubuntu 打包成 .deb、在 Fedora 打包成 .rpm。選 IBus 是因為它是
Ubuntu、Fedora 的 GNOME 預設輸入法框架。

## 架構

```text
ibus-daemon
  -> ibus-engine-chiakey (IBusFactory, main.cpp)
  -> ChiaKeyIBusEngine (IBusEngine 子類別，每個 input context 一個)
  -> Session (按鍵轉換與顯示邏輯，不依賴 IBus；按鍵對應在 KeyMapping)
  -> ChiaKeyCore (Runtime / Engine) -> OVIMMandarin -> Formosa + Manjusri + SQLite 詞庫
```

- 每個行程一個 `ChiaKey::Runtime`，每個 IBus engine instance 一個 `ChiaKey::Engine`（`ChiaKeyCore.h` 的要求）。
- `Session` 把 X keysym 與 IBus modifier 轉成 `ChiaKey::KeyEvent`，規則與 Windows 版相同：
  沒有組字時，編輯鍵（Enter、Backspace、方向鍵等）、Ctrl/Alt 組合鍵與數字鍵盤交給 app；
  組字中被引擎拒絕的可列印字元，先送出組字再輸入該字，不插進組字中間。
- 程式告知焦點欄位是密碼或 PIN（IBus content type）時，所有按鍵直接交給程式，不進引擎，
  也就不顯示注音、不學習；進入這種欄位時先送出組字。做法與 ibus-chewing 相同。
- 單按 Shift（放開時判斷）切換中英；Shift+Tab 補全手勢的 Shift 放開交給引擎（`wantsShiftRelease`）。
  中英狀態整個行程共用。
- 顯示：`committedText` 用 `commit_text`，組字（注音插在游標處）用 preedit，選取區段加底色；
  模式為 `IBUS_ENGINE_PREEDIT_COMMIT`，焦點移開時由 client 送出畫面上的組字。
  候選字放進 `IBusLookupTable`，頁大小與標籤來自選字鍵；點選時以「目前頁 × 每頁數 + 頁內索引」換成
  `selectCandidate` 的絕對索引。

## 設定與資料

- `~/.config/chiakey/chiakey.conf`（GKeyFile）存 host 的設定，第一次啟動時寫入帶註解的預設值；
  focus in 時檢查 mtime，有改就重新套用（`Runtime::setConfig`），不必重開 IBus。
- 面板屬性：中英切換、暫停學習、聯想詞（寫回設定檔）、開啟設定檔（`xdg-open`）。
  在 focus in、enable 與 reset 時都會送給面板（同 ibus-chewing），面板漏收一次還有下一次。
- 學習記錄與使用者詞：`~/.local/share/chiakey`（`RuntimePaths::writablePath`）。
- 詞庫：套件內附 V2 套件於 `/usr/share/chiakey/LexiconV2`，以 `lexiconDatabasePath` 載入。
  開發與測試可用環境變數 `CHIAKEY_LEXICON_DB` 指定別的 `lexicon.db`。

## Core 的建置

Linux 上 core 不需改動：ECDSA verifier 用 OpenSSL，下載器用 libcurl（這個 host 沒用到下載器，
但 core 的 CMake 在設定時就需要 libcurl 的開發套件）。core 以 `EXCLUDE_FROM_ALL` 加入，只建
`chiakey_core` 與相依的 library。

## 已知限制

- 沒有 app 內的詞庫更新、圖形設定程式、詞彙編輯器與符號表面板。
- 只有 IBus；Fcitx 5 需要另一個前端（可共用 `Session`）。

## 套件

每個發行版版本各自建置一個套件，檔名帶發行版與版本（如 `ibus-chiakey_2.0.0_ubuntu22.04_amd64.deb`、
`ibus-chiakey_2.0.0_fedora45_x86_64.rpm`），因為套件依賴建置它的系統的 library 版本。.deb 的依賴由
`dpkg-shlibdeps` 算出，.rpm 的由 rpm 自己掃描（AUTOREQ）。CI 目前建置 Ubuntu 22.04、24.04、26.04
與 Fedora 44、45；GitHub 預計 2027-04-17 停止支援 Ubuntu 22.04 的 runner，之後 22.04 要改在容器裡建置。

## 驗證

- 單元測試（GoogleTest，`Tests/Unit/`，`gtest_discover_tests` 讓每個案例都是一個 ctest 測試）：
  - `Utf8Test`、`KeyMappingTest`：UTF-8 輔助函式與 X keysym／modifier 的對應。
  - `SessionTest`：在小型測試詞庫上驅動 `Session`，涵蓋組字、注音在游標處、候選字（含 BMP 以外的字、
    選字鍵、頁內點選）、哪些鍵交給 app、Shift 切換中英、切換時送出組字、沒有引擎時的行為，
    以及開啟／暫停學習時選字有沒有寫進學習資料庫。
  - `HostConfigTest`：設定檔的預設值與帶註解的範本、每個設定的讀取、錯誤值退回預設、存檔保留使用者的註解、
    資料夾權限與環境變數覆寫的路徑。
  - `RealLexiconTest`：設定 `CHIAKEY_TEST_LEXICON_DB` 時，用正式詞庫測常用詞與多頁候選字的翻頁點選。
- `Tests/run-ibus-e2e.sh`：在私有 D-Bus session 起 `ibus-daemon`，由 component 檔啟動引擎，
  用 python3-gi 對 input context 打字並檢查 commit、preedit 與 lookup table；
  `--installed` 測已安裝在 `/usr` 的套件。
- CI（`.github/workflows/linux.yml`）在每個發行版跑 `Packaging/ci-build-and-test.sh`：建置、
  單元測試（含正式詞庫案例）、e2e、打包、安裝、再對安裝好的套件跑 e2e。
