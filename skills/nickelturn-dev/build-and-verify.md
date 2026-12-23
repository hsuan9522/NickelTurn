# 建置、發版與驗證

## 建置

clone 後先取得 submodule，否則 `NickelHook/` 是空的，make 會失敗：

```sh
git submodule update --init --recursive
sh build.sh        # 需要 Docker，產出 dist/KoboRoot.tgz
```

- `build.sh` 固定建置 `full`，不接受韌體版本參數。目前所有韌體共用一份安裝檔。
- `build.sh` 會先刪除舊的 `dist/KoboRoot.tgz`，成功後才放入新檔。CI 不使用 `build.sh`，而是直接執行 make，並從專案根目錄取 `KoboRoot.tgz`，所以不可把 Makefile 的輸出改到 `dist/`。
- 替使用者另外保留的測試版放在 `dist/<名稱>/KoboRoot.tgz`，用資料夾名稱區分，例如 `dist/4.38-test/`。安裝時檔名必須是 `KoboRoot.tgz`，不可改名。`dist/` 不提交。
- `smoke` 版要直接呼叫 make：以 `build.sh` 中相同的 `docker run` 參數，改成 `NT_BUILD=smoke`。
- 切換 `full` 和 `smoke` 時一定要先 `clean`。

## 發版

CI（`.github/workflows/build.yml`）會在 push 到 `master`、對 `master` 開 PR，以及推送 `v*` tag 時建置，安裝檔可從該次 Actions 執行頁面下載。只有 `v*` tag 建置成功後會自動公開 GitHub Release。要等 `master` 上的 commit 建置成功，才能對它打 tag；v1.3.0 與 v1.3.1 就是打 tag 後才發現建置失敗。

- 打 tag 前，先在本機以 `sh test.sh` 測試、以 `sh build.sh` 建置要發佈的那個 commit，並完成實機驗證。
- 推送 tag 等於公開發佈，要先取得使用者同意。
- `NickelHook/` 是 submodule，直接改裡面的檔案不會進到 CI。需要修改時，做成建置時套用的 patch。

## 驗證

### 韌體測試

```sh
sh test.sh         # 需要 Docker；第一次會從 Kobo 官方下載約 430 MB 韌體到 .cache/firmware
```

改過 `src/` 後都要執行。它會建置目前的原始碼，再對 `tests/firmware.tsv` 列出的每版韌體檢查：

1. `src/nickelturn_plugin.c` 列出的函式都在，hook 也裝得上。清單直接取自原始碼。
2. 以 qemu 載入該韌體的 libnickel 與外掛，確認初始化完成、閱讀選單有直橫按鈕。
3. 逐一拿掉每個函式，確認外掛不會當機；缺少必要函式時會停用並建立不相容提示。

要測既有的檔案，執行 `sh test.sh --plugin libnickelturn.so`。支援新韌體時，在 `tests/firmware.tsv` 加一行。韌體檔不可提交。

它不會開書，也不會按下按鈕。通過只代表外掛載得起來，不代表切換功能正確。

### 實機驗證

沒有實機就要明說「未在 Kobo 上驗證」，並把相關項目交給使用者測。4.38（Libra 2、Elipsa、Sage）的重新載入走不同的路徑，改到時要請該機型的使用者試裝。不可為了測試把 4.38 刷進 Clara BW 等其他機型。

2026-12-23 的驗證狀態，有新結果時直接更新：

| 項目 | 狀態 |
| --- | --- |
| 4.45（Clara BW） | 支援 4.38 的新版已安裝，使用者回報執行成功 |
| 4.46 | 新版只通過 `test.sh`，未在實機驗證 |
| 4.38 | 新版只通過 `test.sh`，啟動和切換都未在實機驗證 |
| 不相容提示 | `test.sh` 確認會建立，未在實機看過畫面 |
| 在 WSL 執行 `test.sh` | 使用者的電腦用這個方式，尚未回報通過 |

驗證清單：

- [ ] 重開機後正常進入 Nickel，log 出現 `initialization complete`
- [ ] 原始橫排與原始直排的 KEPUB 各切換一次來回，閱讀位置都有還原
- [ ] 切換後，滑動翻頁方向、進度列樣式、進度列兩端的章節箭頭都符合新方向
- [ ] 關書再開、重開機後，仍記得該書的模式
- [ ] 換到另一本 KEPUB，不受前一本影響
- [ ] 換到 PDF 或一般 EPUB，沒有直橫按鈕，翻頁方向正常
- [ ] 連續快按按鈕、剛開書就按，都不會當機

### 看 log

```sh
logread | grep NickelTurn | tail -n 120
```

持久 log 在 `/mnt/onboard/.adds/nickel-turn/nickel-turn.log`，滿 256 KiB 會清空重寫。升級後舊內容仍在，要先看時間，確認是這次開機寫的。

NickelHook 自己中止外掛時，另外會在 `/mnt/onboard/` 產生 `NickelTurn_<年份減 1900>-<月份減 1>-DD_HH-MM-SS.log`，由 `NickelHook/nh.c` 的 `nh_dump_log()` 寫入。例如 `126-11-23` 是 2026 年 12 月 23 日：

- v2.0.0 缺少沒有標 `.optional` 的函式時就會產生，而且 `nickel-turn.log` 不會有這次的紀錄。4.38 就是這種情況。
- 現在缺少函式只會停用功能，原因寫在 `nickel-turn.log`。只有無法載入 libnickel、無法建立狀態資料夾或 Qt timer、解除安裝清理失敗這類情況才會產生。
- 內容是整台裝置的 `logread`，可能含個人資訊。請使用者只貼含 `NickelTurn` 的行，不要公開整份。
- 已決定暫不更改它的位置。

| log 訊息 | 意思 |
| --- | --- |
| `required symbol unavailable name=…` | 韌體缺少必要函式，切換功能已停用。見 [firmware.md](firmware.md) |
| `reload path=… toolbar constructor=…` | 使用哪一組函式。4.38 是 `page action`、`legacy`；4.45 與 4.46 是 `reloadChapter`、`current` |
| `firmware is incompatible; layout toggle disabled` | 初始化檢查沒通過，往上看原因 |
| `toolbar toggle request expired` | 等了約 3 秒仍不知道原始方向，或沒有 webkit view |
| `delayed native anchor restore canceled` | 還原位置前，書或方向狀態已改變 |
| `mode JSON was invalid or unreadable` | 既有 JSON 壞了，外掛拒絕覆寫，切換會失敗 |
| `chapter routing timed out` | 進度列的 view 約 1 秒內沒出現，章節箭頭維持原生行為 |
