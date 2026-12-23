---
name: nickelturn-dev
description: 修改、除錯、建置或發版 NickelTurn（Kobo 直橫排切換外掛）時使用。涵蓋 src/ 的 hook 架構、切換流程、不可違反的安全規則、建置限制與實機驗證清單。要查 libnickel 符號、反組譯或支援新韌體時，改用 kobo-firmware-re。
---

# NickelTurn 開發

NickelTurn 是載入 Kobo 閱讀器主程式 Nickel 的 NickelHook 外掛。程式出錯會讓使用者的閱讀器當掉，所以「安全地不作用」永遠優先於「勉強作用」。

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

1. 先用 `kobo-firmware-re` 確認符號存在於所有支援的韌體，並確認參數與回傳方式。
2. 在 `nickelturn_plugin.c` 加入 `extern` 和 hook 或 dlsym 項目，在 `nickelturn.cc` 的 `extern "C"` 區塊加入指標定義。
3. 決定必要或選用：
   - 缺了就無法安全切換：不設 `.optional`，並加入 `nickelturn_initialize` 的 `required_symbols` 和名稱清單，兩個陣列的順序要一致。
   - 缺了只影響外觀或附加功能：設 `.optional = true`，每個呼叫點都要檢查空指標並安全略過。

## 建置

clone 後先取得 submodule，否則 `NickelHook/` 是空的，make 會失敗：

```sh
git submodule update --init --recursive
sh build.sh        # 需要 Docker，產出 KoboRoot.tgz
```

- `build.sh` 固定建置 `full`，不接受韌體版本參數。目前所有韌體共用一份安裝檔。
- `smoke` 版要直接呼叫 make：以 `build.sh` 中相同的 `docker run` 參數，改成 `NT_BUILD=smoke`。
- 切換 `full` 和 `smoke` 時一定要先 `clean`。

## 發版

CI（`.github/workflows/build.yml`）只在推送 `v*` tag 時執行，成功後會自動公開 GitHub Release。一般 push 和 PR 都不會建置，v1.3.0 與 v1.3.1 就是打 tag 後才發現建置失敗。

- 打 tag 前，先在本機以 `sh build.sh` 建置要發佈的那個 commit，並完成實機驗證。
- 推送 tag 等於公開發佈，要先取得使用者同意。

## 驗證

專案沒有自動化測試，建置成功不代表功能正確。沒有實機就要明說「未在 Kobo 上驗證」，並把相關項目交給使用者測：

- [ ] 重開機後正常進入 Nickel，log 出現 `initialization complete`
- [ ] 原始橫排與原始直排的 KEPUB 各切換一次來回，閱讀位置都有還原
- [ ] 切換後，滑動翻頁方向、進度列樣式、進度列兩端的章節箭頭都符合新方向
- [ ] 關書再開、重開機後，仍記得該書的模式
- [ ] 換到另一本 KEPUB，不受前一本影響
- [ ] 換到 PDF 或一般 EPUB，沒有直橫按鈕，翻頁方向正常
- [ ] 連續快按按鈕、剛開書就按，都不會當機

看 log：

```sh
logread | grep NickelTurn | tail -n 120
```

持久 log 在 `/mnt/onboard/.adds/nickel-turn/nickel-turn.log`，滿 256 KiB 會清空重寫。

| log 訊息 | 意思 |
| --- | --- |
| `required symbol unavailable name=…` | 韌體缺少必要函式，外掛已停用。轉用 `kobo-firmware-re` |
| `toolbar toggle request expired` | 等了約 3 秒仍不知道原始方向，或沒有 webkit view |
| `delayed native anchor restore canceled` | 還原位置前，書或方向狀態已改變 |
| `mode JSON was invalid or unreadable` | 既有 JSON 壞了，外掛拒絕覆寫，切換會失敗 |
| `chapter routing timed out` | 進度列的 view 約 1 秒內沒出現，章節箭頭維持原生行為 |

## 已知問題

以下是 2026-12-23 只讀程式碼得到的結論，沒有實機重現。動手前先確認是否仍存在，修好後請刪掉該項。

- **書籍狀態可能帶到下一本非 KEPUB**：`g_active_content_id` 與 `g_active_webkit_view` 只在開啟 KEPUB 時更新，離開時不清除。接著開 PDF，可能沿用上一本的滑動方向、留下按鈕；這時按下去會用到舊的 webkit view 指標，有當機風險。
- **部分失敗沒有畫面提示**：缺少必要函式而停用，或點擊等候逾時，都只寫 log。
