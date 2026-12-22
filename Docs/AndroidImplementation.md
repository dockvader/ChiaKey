# Android 版千秋輸入法（ChiaKey Android）

Android 版位於 `ChiaKey-Source/Loaders/Android/`，採用 Gboard 台灣注音鍵盤操作體驗，底層透過 JNI 直接連結共用 C++ 核心 `ChiaKeyCore`，並使用千秋 V2 詞庫（`lexicon.db`、`bigrams.ckb`、`chars.ckc`、`trigrams.ckt`）與 `associated_phrases` 關聯詞資料表。

## 架構

```text
ChiaKeyInputMethodService (Kotlin)
  ├── KeyboardView         Gboard 風格注音／英文／符號鍵盤（按鍵預覽、長按數字／符號、連刪、空白鍵滑動游標）
  ├── CandidateStripView   上方候選列／閒置快捷列／關聯詞橫向捲動列
  ├── CandidateGridView    展開後的多欄候選字面板
  └── ChiaKeyNative (JNI)  -> libchiakey_jni.so (chiakey_jni.cpp)
                             ├── ChiaKeyCore (Runtime / Engine) -> OVIMMandarin -> Formosa + Manjusri
                             └── SQLite 唯讀查詢 lexicon.db 的 associated_phrases 關聯詞
```

## 已實作功能

- **Gboard 台灣大千注音 5 列配置**：支援標準 41 鍵注音（一聲使用空白鍵），第一列長按可輸入數字 `1`–`0` 與 `-`，逗號／句號長按輸入常用標點。
- **英文 QWERTY 與雙頁符號鍵盤**（`?123`、`=\<`）：支援 Shift 與雙擊 CapsLock；注音模式下符號頁提供全形標點。
- **Gboard 互動手感**：按鍵浮動預覽、震動／音效回饋、長按 Backspace 連續刪除、空白鍵左右滑動移動游標、動態 Enter 動作鍵（搜尋／傳送／前往／下一項／完成）。
- **千秋詞庫與關聯詞**：
  - 組字中由 `ChiaKeyCore` 產生智慧選字與候選清單，支援橫向捲動與展開多欄網格選字。
  - 送出文字或點選候選後，立即查詢千秋 `lexicon.db` 的 `associated_phrases` 顯示關聯詞，點選後直接送出並串接下一組關聯詞。
- **隱私與相容性**：密碼／PIN 欄位自動切為英文且不進引擎、不學習；支援 `IME_FLAG_NO_PERSONALIZED_LEARNING` 無痕模式暫停學習。
- **V2 詞庫管理（`LexiconManager`）**：
  - 可直接下載最新簽章版千秋 V2 詞庫（先 CDN 後 GitHub 備援），在解析 `manifest.json` 前以 Android 內建 `java.security.Signature`（`SHA256withECDSA`）驗證 `2026a` 公鑰簽章，並逐檔驗證檔案大小與 SHA-256。
  - 也可透過系統檔案選取器（SAF）從本機匯入 `lexicon.db`、`bigrams.ckb`（以及選用的 `chars.ckc`、`trigrams.ckt`）。
- **深淺色主題**：跟隨系統夜間模式自動切換 Gboard 風格配色。

## 建置與測試

需要 Android SDK（`platforms;android-35`、`build-tools;35.0.0`、`ndk;27.2.12479018`、`cmake;3.22.1`）與 Gradle 8.8+ / JDK 17+。

```sh
cd ChiaKey-Source/Loaders/Android
gradle testDebugUnitTest assembleDebug
```

Debug APK 輸出位置：

```text
ChiaKey-Source/Loaders/Android/app/build/outputs/apk/debug/app-debug.apk
```

## 已知限制與後續項目

- 目前尚不支援詞庫自動背景更新與模糊音／聲調省略輸入。
- 尚未整合 Android 內建剪貼簿歷史、語音輸入與 Emoji 面板。
- 後續可加入 `LexiconV2` format 2/3 自動探測與本機詞庫匯入時的 `pairing_id` 驗證。
