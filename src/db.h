/* db.h - 資料庫模組：用 SQLite 儲存收支紀錄與預算
 * 除非另外說明，函式成功回傳 1，失敗回傳 0。 */
#ifndef DB_H
#define DB_H

#include "ledgerlib.h"

typedef struct {
    char category[CATEGORY_LEN];
    long long total;
} CategoryTotal;

int  db_open(const char *utf8_path);
void db_close(void);
const char *db_error(void);

int  db_insert(const Record *record);
int  db_update(const Record *record);
int  db_delete(int id);

/* 查詢某月紀錄；keyword 為空字串代表不篩選。
 * *out 由函式配置，呼叫者要 free()。回傳筆數，失敗回傳 -1。 */
int  db_query_month(int year, int month, const char *keyword, Record **out);

/* 某月收入或支出的總和 */
int  db_month_total(int year, int month, int type, long long *total);

int db_year_total(int year, int type, long long* total);

/* 某月各類別支出（由大到小），回傳類別數，失敗回傳 -1 */
int  db_category_totals(int year, int month, CategoryTotal *out, int max_count);

/* 每月預算；amount 為 0 代表取消。沒有設定時 db_get_budget 給 0 */
int  db_set_budget(const char *category, int amount);
int  db_get_budget(const char *category, int *amount);

/* 交易：大量匯入時使用 */
int  db_begin(void);
int  db_commit(void);
void db_rollback(void);

#endif
