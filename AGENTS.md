# NickelTurn 開發說明

NickelTurn 是在 Kobo 閱讀器上切換 KEPUB 直橫排的 NickelHook 外掛。

**修改、除錯或審查程式碼前，先讀完 [skills/nickelturn-dev/SKILL.md](skills/nickelturn-dev/SKILL.md)。** 裡面有程式架構和不可違反的安全規則。

其他檔案在需要時再讀：

| 要做的事 | 檔案 |
| --- | --- |
| 建置、發版、實機驗證、看 log | [build-and-verify.md](skills/nickelturn-dev/build-and-verify.md) |
| 支援新韌體、檢查符號與 ABI、執行反組譯 | [firmware.md](skills/nickelturn-dev/firmware.md) |
| 進度列、箭頭與方向的原生行為，或 4.46 函式位址 | [libnickel-notes.md](skills/nickelturn-dev/libnickel-notes.md) |

## Git

- 沒有使用者明確同意，不可 push、推送 tag 或開 PR。推送 `v*` tag 會自動公開發佈。
- `so/` 裡是 Kobo 的專有檔案，不可提交。
