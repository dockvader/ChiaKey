# Android 版千秋輸入法（ChiaKey Android）

Android 版位於 `ChiaKey-Source/Loaders/Android/`，採用 Gboard 台灣注音鍵盤操作體驗，底層透過 JNI 直接連結共用 C++ 核心 `ChiaKeyCore`，並使用千秋 V2 詞庫（`lexicon.db`、`bigrams.ckb`、`chars.ckc`、`trigrams.ckt`）與 `associated_phrases` 關聯詞資料表。

## 架構

```text
ChiaKeyInputMethodService (Kotlin)
  ├── zhuyin_preview_bar   浮在候選／關聯詞列上方的注音組字預覽條
  ├── CandidateStripView   上方候選列／閒置快捷列／關聯詞橫向捲動列
  ├── KeyboardView         Gboard 風格注音／英文／符號鍵盤（按鍵預覽、長按數字／符號、連刪、空白鍵滑動游標／長按一聲 ˉ）
  ├── CandidateGridView    展開後的多欄候選字面板
  └── ChiaKeyNative (JNI)  -> libchiakey_jni.so (chiakey_jni.cpp)
                             ├── ChiaKeyCore (Runtime / Engine) -> OVIMMandarin -> Formosa + Manjusri
                             ├── FastZhuyinIndex（手機快拼：免打聲調／聲母簡拼即時查 unigrams）
                             └── SQLite 唯讀查詢 lexicon.db 的 associated_phrases 關聯詞
```

## 已實作功能

- **Gboard 台灣大千注音 5 列配置**：支援標準 41 鍵注音，第一列長按可輸入數字 `1`–`0` 與 `-`，逗號／句號長按輸入常用標點；空白鍵快拼時點擊直接送出第一候選詞，長按可輸入明確一聲 `ˉ` 篩選。
- **注音預覽條**：位於候選列／關聯詞列上方，組字中即時顯示分段注音（如 `ㄋㄧˇ ㄏㄠ`、`ㄐ ㄊ`），點擊預覽條可直接送出原始注音。
- **手機快拼模式（預設開啟，可在設定切換）**：
  - 不必輸入聲調即可即時跳出候選詞，支援**無聲調完整拼法**（`ㄋㄧㄏㄠ` → `你好`）、**聲母簡拼**（`ㄋㄏ` → `你好`、`ㄐㄊ` → `今天`、`ㄅㄓㄉ` → `不知道`）與**混合聲調**（`ㄋㄧˇㄏ` → `你好`、`ㄋㄧˊ` → `尼`）。
  - 依千秋 `lexicon.db` 的 `unigrams` 真實機率排序，有輸入介母／韻母時優先呈現完整韻母相符的字（例如 `ㄋㄧ` 會把 `你` 排在 `年` 之前）。
  - 支援**部分選字**（在 `ㄋㄏ` 點選 `你` 後會保留 `ㄏ` 並立即顯示 `ㄏ` 候選），完整選字後立刻串接千秋 `associated_phrases` 關聯詞。
  - 若在設定關閉快拼，則切回原本嚴格需聲調的 `ChiaKeyCore` 整句組字模式（同樣會於上方預覽條顯示組字中注音）。
- **英文 QWERTY 與雙頁符號鍵盤**（`?123`、`=\<`）：支援 Shift 與雙擊 CapsLock；注音模式下符號頁提供全形標點。
- **Gboard 互動手感**：按鍵浮動預覽、震動／音效回饋、長按 Backspace 連續刪除、空白鍵左右滑動移動游標、動態 Enter 動作鍵（搜尋／傳送／前往／下一項／完成）。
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
