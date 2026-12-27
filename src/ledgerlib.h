/* ledgerlib.h - 自訂函式庫：紀錄結構、日期、金額、排序、CSV 欄位處理
 * 這個函式庫只用到標準 C，不依賴 Win32 或 SQLite，可以搬到別的專案使用。 */
#ifndef LEDGERLIB_H
#define LEDGERLIB_H

#include <stdio.h>
#include <stddef.h>

#define TYPE_EXPENSE 0
#define TYPE_INCOME  1

#define DATE_LEN     11   /* "YYYY-MM-DD" + '\0' */
#define CATEGORY_LEN 32
#define NOTE_LEN     256
#define MAX_AMOUNT   999999999

/* 一筆收支紀錄（文字一律為 UTF-8） */
typedef struct {
    int  id;
    char date[DATE_LEN];
    int  type;
    char category[CATEGORY_LEN];
    int  amount;
    char note[NOTE_LEN];
} Record;

/* 比較函式：a 應排在 b 前面回傳負數，相等回傳 0，否則回傳正數 */
typedef int (*RecordCompare)(const Record *a, const Record *b);

/* 日期 */
int  days_in_month(int year, int month);
int  is_valid_date(const char *text);
void shift_month(int *year, int *month, int delta);

/* 金額 */
int  parse_amount(const char *text, int *out);
void format_money(long long value, char *out, size_t size);

/* 排序（遞迴的合併排序），成功回傳 1，記憶體不足回傳 0 */
int  sort_records(Record *records, int count, RecordCompare compare);
int  compare_by_date(const Record *a, const Record *b);
int  compare_by_type(const Record *a, const Record *b);
int  compare_by_category(const Record *a, const Record *b);
int  compare_by_amount(const Record *a, const Record *b);
int  compare_by_note(const Record *a, const Record *b);

/* CSV：把一行切成多個欄位（會直接修改 line），回傳欄位數，格式錯誤回傳 -1 */
int  csv_split(char *line, char *fields[], int max_fields);
void csv_write_field(FILE *fp, const char *text);

#endif
