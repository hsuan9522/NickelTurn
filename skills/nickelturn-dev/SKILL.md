---
name: nickelturn-dev
description: 修改、除錯、建置、發版 NickelTurn（Kobo 直橫排切換外掛），或查 libnickel 符號、反組譯、檢查新韌體相容性時使用。涵蓋 hook 架構、安全規則、建置與實機驗證、韌體檢查流程，以及進度列、章節箭頭與閱讀方向的反組譯筆記。
---

# NickelTurn 開發

NickelTurn 是載入 Kobo 閱讀器主程式 Nickel 的 NickelHook 外掛。程式出錯會讓使用者的閱讀器當掉，所以「安全地不作用」永遠優先於「勉強作用」。

## 先讀哪一份

改 `src/` 前先讀完本頁。其他情況再讀對應的檔案：

| 要做的事 | 檔案 |
| --- | --- |
| 建置、發版、實機驗證、看 log | [build-and-verify.md](build-and-verify.md) |
| 支援新韌體、檢查符號與 ABI、執行反組譯 | [firmware.md](firmware.md) |
| 了解滑桿、進度列、箭頭與方向的原生行為，或查 4.46 函式位址 | [libnickel-notes.md](libnickel-notes.md) |

## 檔案分工

| 檔案 | 內容 |
| --- | --- |
| `src/nickelturn_plugin.c` | hook 與 dlsym 清單。所有 Kobo 符號名稱都以這裡為準 |
| `src/nickelturn.cc` | 全部功能：hook 實作、JSON 快取、切換流程、工具列按鈕、初始化檢查 |
| `src/nickelturn_chapter_route.h` | 進度列章節箭頭的 QObject 路由，唯一需要 moc 的檔案 |
| `src/nickelturn_log.c` | 兩種 log 函式 |
| `src/nickelturn_smoke.c` | 只測試載入的 `NT_BUILD=smoke` 版本 |

## 切換流程

1. **開書**：`Content::getBookId` 的 hook 只在 caller 是 `KepubBookReader::renderShortcover` 時記錄 ContentID，並把來源方向重設為未知。
2. **判斷原始方向**：由 `WebkitView::setWritingDirection` 的值（`3` 直排、`0` 橫排）和書籍 CSS 的 `writing-mode` 判斷。直排書可能先短暫回報 `0`，所以橫排要延後 3 個 tick 才確認。
3. **點按鈕**：只排入請求，由 250 ms 的 Qt timer 執行。方向未就緒時最多等 12 個 tick（約 3 秒）。
4. **執行切換**（`processNickelTurnToggleRequest`）：擷取書籤 → 寫入 JSON → 設定書寫方向 → 設定翻頁方向 → `updateHtmlCss` → `reloadChapter`。JSON 寫入失敗就不改排版。
5. **還原位置**：4 個 tick 後以 `ReadingView::goToBookmark` 還原，最後才同步進度列樣式，避免被還原動作蓋掉。

ContentID 原樣當作 JSON 的 key，不可正規化 `file://` 或路徑。

## 不可違反的規則

**檔案 I/O**
- CSS 與閱讀 hook 內不做檔案 I/O，只查記憶體快取。`nickelturn_event_log` 會寫檔，只能用在初始化、Qt timer 與 Qt signal handler；render hook 內用 `nickelturn_log`。
- 檔案開啟後要立刻關閉，不可跨越 USB 傳輸模式持有 descriptor。
- 寫 JSON 維持 write → `fsync` → close → rename。既有 JSON 讀取或解析失敗時，不可覆寫它。

**載入與記憶體**
- 不可在全域放會配置記憶體的 Qt container。建構子會在 NickelHook 的 failsafe 建立前執行，所以模式快取才用 POD。
- 不使用 C++ 標準函式庫，也不引入或連結 QtWebKit。
- `NickelHook` descriptor 留在 C 檔，不改用 `NickelHook(...)` 巨集。NickelTC 的舊 GCC 不接受。
- 編譯開了 `-Wall -Wextra -Werror`，警告就是建置失敗。

**hook 與狀態**
- 每個 hook 先檢查原始函式指標，並在 `g_runtime_ready` 為 false 時維持原生行為。
- 只該對 KEPUB 作用的 hook，以 `wasCalledFromSymbol` 確認 caller，不可寫死位址或 offset。
- 閱讀狀態受 `g_source_mode_mutex` 保護，以 `snapshotActiveReaderState()` 一次讀取。
- 延後執行的工作，要重新比對 ContentID、webkit view 與 `g_direction_generation`，狀態變了就取消。
- Qt widget 用 `QPointer` 持有，且只在 GUI thread 操作。不可在 Kobo 的 clicked signal 內直接重排版面。
- 擷取的 Bookmark 在每條路徑（含失敗與取消）都要以 `destroyCapturedBookmark` 釋放一次。

## 新增一個 Kobo 函式

1. 先依 [firmware.md](firmware.md) 確認符號存在於所有支援的韌體，並確認參數與回傳方式。
2. 在 `nickelturn_plugin.c` 加入 `extern` 和 hook 或 dlsym 項目，在 `nickelturn.cc` 的 `extern "C"` 區塊加入指標定義。
3. 決定必要或選用：
   - 缺了就無法安全切換：不設 `.optional`，並加入 `nickelturn_initialize` 的 `required_symbols` 和名稱清單，兩個陣列的順序要一致。
   - 缺了只影響外觀或附加功能：設 `.optional = true`，每個呼叫點都要檢查空指標並安全略過。

## 已知問題

以下是 2026-12-23 只讀程式碼得到的結論，沒有實機重現。動手前先確認是否仍存在，修好後請刪掉該項。

- **書籍狀態可能帶到下一本非 KEPUB**：`g_active_content_id` 與 `g_active_webkit_view` 只在開啟 KEPUB 時更新，離開時不清除。接著開 PDF，可能沿用上一本的滑動方向、留下按鈕；這時按下去會用到舊的 webkit view 指標，有當機風險。
- **部分失敗沒有畫面提示**：缺少必要函式而停用，或點擊等候逾時，都只寫 log。
