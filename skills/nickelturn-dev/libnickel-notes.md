# libnickel 反組譯筆記

> 檔案來源： `libnickel.so.1.0.0` 位於韌體中的 `usr/local/Kobo/libnickel.so.1.0.0`。

本文記錄 NickelTurn 對 Kobo 閱讀進度滑桿的反組譯觀察，避免重複尋找同一批函式。反組譯指令見 [firmware.md](firmware.md)。

## 容易搞混的元件

- **兩種滑桿**：`QuickTurnSlider` 和閱讀選單進度列的 `BreadcrumbSlider` 是不同元件。使用者說的進度列是後者，NickelTurn 也只改後者。
- **三組箭頭**：進度列兩端的章節箭頭是 `ReadingMenuScrubberView::left()/right()`；`goBackLeft()/goBackRight()` 是書籤歷史的返回按鈕；閱讀區兩側的箭頭是逐頁翻頁。NickelTurn 只改第一組。
- **兩個方向函式**：`leftToRightPageProgressDirection()` 決定滑動翻頁，被 NickelTurn hook；`leftToRightWritingDirection()` 只被讀取，用於進度列樣式和章節箭頭。
- **`QuickTurnEventFilter` 建構函式的參數**：整數是滑桿區寬度（實機為 `120`），最後的 bool 固定為 `1`。兩者都不是方向。

## 已確認、不要重試的做法

- 只設定 `setThickLineEnabled`／`setInverseThickLineEnabled` 再 `update()`，樣式不會變。還要對 style 做 unpolish／polish。
- 不要用 `ReadingView::updateReaderProgress()` 或 `QuickTurnEventFilter::updateSlider()` 更新閱讀選單進度列。它們操作的是另一個滑桿，還可能增加刷新。
- 不要為了更新樣式呼叫 `ReadingMenuScrubberController::updateSlider()`，它會連帶更新位置、章節進度和書籤標記。
- scrubber controller 建構完成時 view 還不存在，要等 `loadView()` 後才能改接章節箭頭。

## ELF 與範圍

- 主要反組譯檔：`libnickel.so.1.0.0`，韌體 4.46.23852，Build ID `8515657b0cb4e08354dba85716b3b93e1984e2d5`。
- 對照檔：`pre-libnickel.so.1.0.0`，韌體 4.45.23697，Build ID `f043a6aed1c782880be5d6075a22619bd8e49dcb`。
- 舊版本線：韌體 4.38.23852，Build ID `11767473334ec01cafac6eea11b6a08206fe428f`。Libra 2 的 kobo8 與 Elipsa、Sage 的 kobo9 韌體內，libnickel 相同。
- 下列函式位址只對應 4.46 ELF；不要直接套用到其他韌體。
- 4.45 ELF 的字串區可找到相同 QuickTurnSlider／QuickTurnEventFilter mangled 名稱，但本文沒有記錄 4.45 的動態符號位址或逐函式反組譯結果。

## 4.46 相關函式位址

位址取自 `arm-nickel-linux-gnueabihf-nm -D -S -C`：

| 函式 | 位址 | 大小 |
| --- | ---: | ---: |
| `QuickTurnSlider::paintEvent(QPaintEvent*)` | `0x00f8ff44` | 未記錄 |
| `QuickTurnSlider::QuickTurnSlider(QWidget*)` | `0x00f90018` | 未記錄 |
| `QuickTurnSlider::updateSliderAppearance()` | `0x00f901ec` | `0x24` |
| `QuickTurnSlider::setLeftToRightWritingDirection(bool)` | `0x00f90210` | `0x28` |
| `QuickTurnSlider::setProgress(int, int)` | `0x00f90238` | `0x26` |
| `QuickTurnEventFilter::QuickTurnEventFilter(QuickTurnDelegate*, QWidget*, QuickTurnSlider*, int, bool)` | `0x00d7113c` | `0x3ec` |
| `QuickTurnEventFilter::updateSlider()` | `0x00d70468` | `0x20` |
| `ReadingView::updateFooter()` | `0x00f9de80` | `0x98` |
| `ReadingView::updateReaderProgress()` | `0x00f9df18` | `0x28` |
| `ReadingView::setupReader(QString const&)` | `0x00fa1350` | `0x11e4` |
| `ReadingView::updateProgressSettings()` | `0x00fa40c0` | `0x88` |

## 已確認的行為

### 重新載入章節與 4.38 的差異

4.46 的 `KepubBookReaderBase::reloadChapter()`（`0x00b7e7b0`，`0x1c`）只做一件事：對 `webView()->page()` 呼叫 `QWebPage::triggerAction(0x35, false)`，`0x35` 是 `ReloadAndBypassCache`。4.38 沒有這個函式，但有 `CustomWebView::page()`（`0x00b9d000`，`0x10`），所以外掛直接執行同樣的動作。沒有找到覆寫 `triggerAction` 的頁面類別。以上由反組譯證實，4.38 未實機驗證。

`ReadingMenuView` 建構函式在 4.38 是 `(QWidget*, bool)`（`0x00f93700`，`0x360`），在 4.46 是 `(QWidget*, QByteArray const&, bool)`（`0x00fcdf40`，`0x72c`）。

### 方向 setter 控制滑桿外觀

`QuickTurnSlider::setLeftToRightWritingDirection(bool)` 的反組譯顯示：

1. 將參數存入 slider 物件位移 `this + 0x26`。
2. 以同一個 bool 呼叫 `TouchSlider::setThickLineEnabled(bool)`。
3. 以相反 bool 呼叫 `TouchSlider::setInverseThickLineEnabled(bool)`。
4. 呼叫 `QuickTurnSlider::updateSliderAppearance()`；該函式會對 Qt style 執行 unpolish/polish。

方向 setter 本身會刷新 style。這些反組譯資料只證明 QuickTurnSlider 的方向和進度更新行為，並不代表它就是使用者所指的閱讀選單進度條。

因此這個 setter 會切換兩種 thick-line 樣式並刷新外觀，與 progress bar 的已讀／未讀視覺樣式有直接關係。

### 方向 bool 也影響 progress 值的映射

`QuickTurnSlider::setProgress(int current, int total)` 會設定最大值為 `total`，再依 `this + 0x26` 的方向 bool 選擇 slider position：

- bool 為 true：position 使用 `current`。
- bool 為 false：position 使用 `total - current`。

所以改方向 bool 不只會改外觀，也會影響下一次 `setProgress` 對 slider value 的映射。只呼叫方向 setter 不會重新計算已經顯示的 value；方向改變後還要透過 `QuickTurnEventFilter::updateSlider()` 重新呼叫 `setProgress`，否則滑桿可暫時保留反向映射的舊值。修改時要保留 Kobo 傳入的原生方向值，不宜只依 writing-mode 猜 true／false。

### Kobo 更新 progress 的呼叫鏈

`ReadingView::updateReaderProgress()` 會更新 footer，接著呼叫 `QuickTurnEventFilter::updateSlider()`。後者讀取閱讀進度，再呼叫 `QuickTurnSlider::setProgress(current, 100)`。`ReadingView::updateFooter()` 本身主要更新 footer 文字。

`ReadingView::setupReader()` 在 `0x00fa15f2` 呼叫 vtable slot `+0x130`，回傳值放入建構函式的整數參數；實機 log 顯示此值為 `120`，應是 slider zone 寬度，不能當成左右方向。最後的 bool 參數固定傳入 `1`，也不是方向值。`QuickTurnEventFilter` 建構函式會從 `ReadingView` 讀取有效方向，並以該值呼叫 slider 的方向 setter。NickelTurn 曾試過追蹤 QuickTurnSlider 並呼叫 `ReadingView::updateReaderProgress()`／`QuickTurnEventFilter::updateSlider()`，但那會操作另一個滑桿，且可能增加刷新；這段試驗程式已從執行期移除。反組譯資料仍保留在本文供日後參考。

### Reading menu 的 BreadcrumbSlider 樣式

`ReadingMenuController::scrubberMenu()` 會建立 `ReadingMenuScrubberController`；其 `loadView()` 建立 `ReadingMenuScrubberView`，並對 `scrubber()` 回傳的 `BreadcrumbSlider` 設定 `TouchSlider::setThickLineEnabled()` 與 `setInverseThickLineEnabled()`。兩組程式路徑分別寫入 `1/0` 與 `0/1`，但目前反組譯尚未證實這兩條路徑各自代表哪種書籍方向。

`TouchSlider` 兩個 setter 只寫入物件欄位 `this + 0x24` 和 `this + 0x25`，不會自行重設樣式。NickelTurn 追蹤 `BreadcrumbSlider` 建構實例，重排後依目前 `ReadingView::leftToRightWritingDirection()` 寫入同一組旗標，再對 widget style 執行 unpolish/polish 並呼叫 `update()`。它不會呼叫 `ReadingMenuScrubberController::updateSlider()`，因為該函式負責位置、章節進度與書籤標記更新。

實機驗證：使用者回報這版修正已成功，能在排版切換後更新進度列樣式。這支持「只改 TouchSlider 旗標並呼叫 update 不足，還需對 style unpolish/polish」的判斷。QuickTurnSlider 與 BreadcrumbSlider 是兩個不同元件；目前程式只改動 BreadcrumbSlider。

### 閱讀選單的頁面箭頭與章節箭頭

使用者實機照片指出閱讀選單有兩組不同的控制：閱讀區左右兩側箭頭負責逐頁移動；進度列左右端的箭頭負責章節跳轉。方向問題只涉及進度列旁的章節箭頭。

4.46 的 `ReadingMenuScrubberView` getter 對應不同 UI 欄位：`left()` 回傳 `Ui` 物件 `+0x24` 的 widget，`right()` 回傳 `+0x2c`；`goBackLeft()` 回傳 `+0x14`，`goBackRight()` 回傳 `+0x1c`。`ReadingMenuScrubberController::loadView()` 對四個 getter 各建立一條 Qt 連線，因此不能把兩組按鈕當成同一組。

已由 `loadView()` 的 GOT relocation 確認 `left()` 的 `TouchLabel::tapped(bool)` 連到 `prevChapter()`，`right()` 的同一訊號連到 `nextChapter()`。`prevChapter()` (`0x00fc383c`) 呼叫 `ReadingView::goToPrevChapter()`；`nextChapter()` (`0x00fc38cc`) 呼叫 `ReadingView::goToNextChapter()`。因此閱讀進度列上的藍色章節箭頭是 `left()/right()` 這組；照片中紅色逐頁箭頭不屬於這兩個章節槽。`goBackLeft()/goBackRight()` 是另一組按鈕；`updateBackButtons()` 會依 bookmark history 與目前位置更新其顯示狀態，不能拿來替代章節按鈕。

4.45 的 `loadView()`（`0x00fb8f04`）與 `prevChapter()`／`nextChapter()`（`0x00fb7c08`／`0x00fb7c98`）也存在相同符號；兩版 `loadView()` 都將 view 指標存於 controller `this + 0x14`。程式在 controller 建構後等待 view 建立，再解除 `left()/right()` 到原生槽的連線，改接依 `ReadingView::leftToRightWritingDirection()` 選擇 `prevChapter()`／`nextChapter()` 的路由；`goBackLeft()/goBackRight()` 和紅色逐頁控制不變。使用者已確認實機章節方向修正成功。每次點擊的診斷 log 已移除，保留路由初始化失敗時的必要錯誤 log。

### 私有物件欄位觀察

4.46 的 `ReadingView::updateReaderProgress()` 從 `ReadingView + 0x118`／`+0x11c` 讀取 QuickTurnEventFilter 的 weak pointer 內容；QuickTurnEventFilter 內的 slider 欄位在 `+0x3c`。這些是私有 ABI 觀察值，不是穩定 API；目前 NickelTurn 不依賴這些欄位，也不呼叫該刷新路徑。
