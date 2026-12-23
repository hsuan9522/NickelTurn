# 韌體相容性與反組譯流程

**開始反組譯前先讀 [libnickel-notes.md](libnickel-notes.md)**，避免重找同一批函式。這份只寫流程，已確認的行為和位址以筆記為準。

## 基本原則

- 位址只對應單一 Build ID。[libnickel-notes.md](libnickel-notes.md) 的位址屬於 4.46.23852，不可套用到其他韌體，也不可寫進程式碼。程式一律以 mangled 名稱解析符號。
- 符號存在不代表相容。參數、回傳方式、物件大小或 enum 值改變時，名稱可能完全一樣。
- 物件欄位位移（如 `this + 0x26`）是私有 ABI 觀察值，只用來理解行為，不要讓程式依賴它。
- 區分「反組譯已證實」「實機已驗證」「推測」，筆記和回報都要標明是哪一種。

## 韌體版本線

Kobo 同時維護兩條版本線，4.38.23852 與 4.46.23852 是同一批發佈的：

| 機型 | 版本線 |
| --- | --- |
| Libra 2、Elipsa、Sage | 4.38，這就是它們的最新版，不能請使用者更新來解決 |
| Clara BW、Clara Colour、Libra Colour | 4.45、4.46 |

- 所有機型共用一份安裝檔。外掛只看函式是否存在來選路徑，不可改成比對韌體版本或機型。
- v2.0.0 在 4.38 無法啟動，因為缺少 `reloadChapter` 和有 `QByteArray` 參數的 `ReadingMenuView` 建構函式。Libra 2 實機的 log 已證實它停在 `reloadChapter`（該裝置的韌體版本未確認）。
- 請使用者回報「裝置資訊」中的軟體版本。「韌體資訊」畫面的 `Kernel Version`（例如 `4.1.15`）是 Linux 核心版本，不是 Kobo 韌體版本。

## 準備檔案

`libnickel.so.1.0.0` 在韌體的 `usr/local/Kobo/` 下。放在專案的 `so/` 資料夾：

- 新版或主要版本：`so/libnickel.so.1.0.0`
- 對照版本：`so/pre-libnickel.so.1.0.0`

`so/` 已被 `.gitignore` 排除。它們是 Kobo 的專有檔案，不可提交。沒有檔案時，可從 `test.sh` 下載到 `.cache/firmware/` 的韌體 zip 取出（在其中的 `KoboRoot.tgz` 內），或請使用者提供。不要憑筆記猜測新韌體的內容。

## 檢查新韌體

### 1. 找出缺少的符號

已公開下載的韌體，在 `tests/firmware.tsv` 加一行（欄位說明在檔案開頭）後執行 `sh test.sh`，見 [build-and-verify.md](build-and-verify.md)。只有 `libnickel.so` 檔案時，用下面的方式。

在專案根目錄用 sh 或 Git Bash 執行。清單直接取自原始碼，因此不會漏：

```sh
export MSYS_NO_PATHCONV=1   # 只有 Git Bash 需要，其他環境無影響
tmp=$(mktemp -d)
grep -oE '"_Z[A-Za-z0-9_]+"' src/nickelturn_plugin.c | tr -d '"' | LC_ALL=C sort -u > "$tmp/used"
docker run --rm --platform linux/amd64 --volume "$PWD:/work:ro" --workdir=/work \
  --entrypoint=arm-nickel-linux-gnueabihf-nm ghcr.io/pgaskin/nickeltc:1.0 \
  -D --defined-only so/libnickel.so.1.0.0 > "$tmp/nm"
awk '{print $NF}' "$tmp/nm" | LC_ALL=C sort -u > "$tmp/defined"
wc -l "$tmp/used" "$tmp/defined"
LC_ALL=C comm -23 "$tmp/used" "$tmp/defined"
```

先確認兩個檔案的行數都不是 0，再看最後一行指令的輸出：列出的就是 libnickel 沒有定義的符號。下列是正常的，不代表不相容：

- `_ZN8QWebPage13triggerActionENS_9WebActionEb`：屬於 QtWebKit，每一版都會列出。
- 兩種 `ReadingMenuView` 建構函式中，另一條版本線的那一個。
- 4.38 的 `reloadChapter`。

`tools/compare_libnickel.py OLD.so NEW.so` 可另外比較 Build ID、位址與函式大小，清單同樣取自原始碼。大小相同不代表 ABI 相同，不可只憑它判斷相容。

### 2. 判斷影響

所有符號在 `src/nickelturn_plugin.c` 都是 `.optional = true`，是否必要由 `nickelturn_initialize` 的 `required_symbols` 決定：

- 在 `required_symbols` 內：停用切換功能，並在使用者打開閱讀選單時提示不相容。
- 不在其中：只失去該功能。例外是 `TouchLabel` 建構函式，少了它就沒有直橫按鈕，等於不能用。

有兩個必要函式在不同韌體有不同版本，擇一即可：

| 用途 | 4.45、4.46 | 4.38 |
| --- | --- | --- |
| 重新載入章節 | `KepubBookReaderBase::reloadChapter()` | `CustomWebView::page()` 加 `QWebPage::triggerAction()`（反組譯已證實動作相同，未實機驗證） |
| 加入直橫按鈕 | `ReadingMenuView(QWidget*, QByteArray const&, bool)` | `ReadingMenuView(QWidget*, bool)` |

### 3. 檢查 ABI

符號都在也要確認下列假設。先比函式大小，有變動的再反組譯新舊兩版對照：

| 假設 | 程式中的位置 |
| --- | --- |
| `Bookmark` 是 16 bytes，由隱藏結果指標回傳，`+4` 是 shared data | `BookmarkStorage`、`destroyCapturedBookmark` |
| `TouchLabel` 物件不超過 256 bytes | `addReaderToolbarToggleButton` 的 `calloc` |
| `WritingDirection` 的直排是 `3`、橫排是 `0` | `NickelTurnWebkitSetWritingDirection`、`processNickelTurnToggleRequest` |
| `addCssToHtml` 以值傳遞 `QString` | `WebkitAddCssToHtmlFn` |
| KEPUB 流程仍由原本的 caller 呼叫被 hook 的函式 | `wasCalledFromSymbol` 的三個使用處 |
| `tapped(bool)` signal 和 `ReadingMenuScrubberView` 等類別名稱不變 | `SIGNAL(...)` 與 `inherits(...)` |

### 4. 實機驗證

依 [build-and-verify.md](build-and-verify.md) 的驗證清單測試。通過後才把新版本寫進 README 的韌體相容性。

## 反組譯單一函式

```sh
# 找位址與大小
docker run --rm --platform linux/amd64 --volume "$PWD:/work:ro" --workdir=/work \
  --entrypoint=arm-nickel-linux-gnueabihf-nm ghcr.io/pgaskin/nickeltc:1.0 \
  -D -S -C so/libnickel.so.1.0.0 | grep 'QuickTurnSlider::'

# 反組譯：stop = 起始位址 + 大小
docker run --rm --platform linux/amd64 --volume "$PWD:/work:ro" --workdir=/work \
  --entrypoint=arm-nickel-linux-gnueabihf-objdump ghcr.io/pgaskin/nickeltc:1.0 \
  -dC --start-address=0x00f90210 --stop-address=0x00f90238 so/libnickel.so.1.0.0
```

PowerShell 寫法：

```powershell
docker run --rm --platform linux/amd64 --volume "${PWD}:/work:ro" --workdir=/work --entrypoint=arm-nickel-linux-gnueabihf-nm ghcr.io/pgaskin/nickeltc:1.0 -D -S -C so/libnickel.so.1.0.0

docker run --rm --platform linux/amd64 --volume "${PWD}:/work:ro" --workdir=/work --entrypoint=arm-nickel-linux-gnueabihf-objdump ghcr.io/pgaskin/nickeltc:1.0 -dC --start-address=0x00f90210 --stop-address=0x00f90238 so/libnickel.so.1.0.0
```

要查 4.45 時，將輸入檔改成 `so/pre-libnickel.so.1.0.0`，並重新取得符號位址和指令，不可沿用 4.46 的位址。

Thumb 函式的符號位址最低位可能是 1，反組譯時要清成 0。

## 記錄新發現

更新 [libnickel-notes.md](libnickel-notes.md)，寫明韌體版本、Build ID、函式的 mangled 或完整名稱、位址與大小，以及證據等級。推翻舊結論時直接改掉舊文字，不要讓兩種說法並存。只有流程或上述重點改變時，才需要修改其他檔案。
