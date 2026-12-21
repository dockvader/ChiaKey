# Linux（IBus）實作說明

最後更新：2026-12-21

Linux 版放在 `ChiaKey-Source/Loaders/Linux-IBus`，是 IBus 輸入法引擎 `ibus-engine-chiakey`，
以 CMake 建置並用 CPack 打包成 .deb。選 IBus 是因為它是 Ubuntu／GNOME 的預設輸入法框架。

## 架構

```text
ibus-daemon
  -> ibus-engine-chiakey (IBusFactory, main.cpp)
  -> ChiaKeyIBusEngine (IBusEngine 子類別，每個 input context 一個)
  -> Session (按鍵轉換與顯示邏輯，不依賴 IBus)
  -> ChiaKeyCore (Runtime / Engine) -> OVIMMandarin -> Formosa + Manjusri + SQLite 詞庫
```

- 每個行程一個 `ChiaKey::Runtime`，每個 IBus engine instance 一個 `ChiaKey::Engine`（`ChiaKeyCore.h` 的要求）。
- `Session` 把 X keysym 與 IBus modifier 轉成 `ChiaKey::KeyEvent`，規則與 Windows 版相同：
  沒有組字時，編輯鍵（Enter、Backspace、方向鍵等）、Ctrl/Alt 組合鍵與數字鍵盤交給 app；
  組字中被引擎拒絕的可列印字元，先送出組字再輸入該字，不插進組字中間。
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
- 學習記錄與使用者詞：`~/.local/share/chiakey`（`RuntimePaths::writablePath`）。
- 詞庫：.deb 內附 V2 套件於 `/usr/share/chiakey/LexiconV2`，以 `lexiconDatabasePath` 載入。
  開發與測試可用環境變數 `CHIAKEY_LEXICON_DB` 指定別的 `lexicon.db`。

## Core 的建置

Linux 上 core 不需改動：ECDSA verifier 用 OpenSSL，下載器用 libcurl（這個 host 沒用到下載器，
但 core 的 CMake 在設定時就需要 libcurl 的開發套件）。core 以 `EXCLUDE_FROM_ALL` 加入，只建
`chiakey_core` 與相依的 library。

## 已知限制

- 沒有 app 內的詞庫更新、圖形設定程式、詞彙編輯器與符號表面板。
- 只有 IBus；Fcitx 5 需要另一個前端（可共用 `Session`）。

## 驗證

- `Tests/SessionTests.cpp`：用 X keysym 驅動 `Session`，涵蓋組字、注音在游標處、候選字（含 BMP 以外的字）、
  哪些鍵交給 app、Shift 切換中英與切換時送出組字。
- `Tests/run-ibus-e2e.sh`：在私有 D-Bus session 起 `ibus-daemon`，由 component 檔啟動引擎，
  用 python3-gi 對 input context 打字並檢查 commit、preedit 與 lookup table；
  `--installed` 測已安裝在 `/usr` 的套件。
- CI（`.github/workflows/linux.yml`）以正式詞庫跑以上測試，再安裝產出的 .deb 跑一次。
