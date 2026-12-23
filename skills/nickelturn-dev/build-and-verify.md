# 建置、發版與驗證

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
| `required symbol unavailable name=…` | 韌體缺少必要函式，外掛已停用。見 [firmware.md](firmware.md) |
| `toolbar toggle request expired` | 等了約 3 秒仍不知道原始方向，或沒有 webkit view |
| `delayed native anchor restore canceled` | 還原位置前，書或方向狀態已改變 |
| `mode JSON was invalid or unreadable` | 既有 JSON 壞了，外掛拒絕覆寫，切換會失敗 |
| `chapter routing timed out` | 進度列的 view 約 1 秒內沒出現，章節箭頭維持原生行為 |
