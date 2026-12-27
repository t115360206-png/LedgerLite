/* csvio.h - CSV 匯出與匯入（讀寫檔） */
#ifndef CSVIO_H
#define CSVIO_H

#include "ledgerlib.h"
#include <wchar.h>

/* 成功回傳 1，無法建立或寫入檔案回傳 0 */
int csv_export(const wchar_t *path, const Record *records, int count);

/* 把檔案內容加入資料庫。成功回傳 1，檔案或資料庫錯誤回傳 0（全部不匯入）。
 * *added 為新增筆數，*skipped 為格式不正確而略過的行數。 */
int csv_import(const wchar_t *path, int *added, int *skipped);

#endif
