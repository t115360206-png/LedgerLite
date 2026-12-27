# 記帳小管家 LedgerLite

用 C 語言、Win32 API 與 SQLite 寫成的 Windows 記帳程式。

## 功能

- 新增、修改、刪除收入與支出
- 依月份瀏覽，用關鍵字搜尋類別或備註
- 點欄位標題排序
- 支出圓餅圖、近六個月收支長條圖
- 每個類別可設定每月預算，超過時跳出提醒
- CSV 匯入與匯出

## 執行方式

1. 用 Visual Studio 開啟 `LedgerLite.sln`（需安裝「使用 C++ 的桌面開發」）
2. 在方案總管對 **LedgerLite** 按右鍵，選「設定為啟始專案」
3. 上方選 `x64`，按 `Ctrl + F5`

資料存在執行檔旁的 `ledger.db`。第一次使用可以匯入 `sample/sample.csv`，裡面是虛構的示範資料。

`LedgerTest` 專案是自動測試；設為啟始專案後執行，會印出檢查結果。

## 檔案

| 檔案 | 功能 |
| --- | --- |
| `src/main.c` | 視窗、按鈕與操作流程 |
| `src/ledgerlib.c/.h` | 自訂函式庫：日期、金額、合併排序、CSV 欄位處理 |
| `src/db.c/.h` | SQLite 資料庫存取 |
| `src/csvio.c/.h` | CSV 檔案讀寫 |
| `src/chart.c/.h` | 用 GDI 畫圖表 |
| `tests/test_ledger.c` | 自動測試 |
| `third_party/sqlite/` | SQLite 原始碼（公有領域） |
