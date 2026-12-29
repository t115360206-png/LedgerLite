/* db.c - 資料庫模組的實作 */
#include "db.h"
#include "../third_party/sqlite/sqlite3.h"
#include <stdlib.h>
#include <string.h>

static sqlite3 *g_db = NULL;

static int run_sql(const char *sql)
{
    return sqlite3_exec(g_db, sql, NULL, NULL, NULL) == SQLITE_OK;
}

int db_open(const char *utf8_path)
{
    if (sqlite3_open(utf8_path, &g_db) != SQLITE_OK) return 0;
    return run_sql(
        "CREATE TABLE IF NOT EXISTS records ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  date TEXT NOT NULL,"
        "  type INTEGER NOT NULL,"
        "  category TEXT NOT NULL,"
        "  amount INTEGER NOT NULL CHECK (amount > 0),"
        "  note TEXT NOT NULL DEFAULT '');"
        "CREATE INDEX IF NOT EXISTS idx_records_date ON records(date);"
        "CREATE TABLE IF NOT EXISTS budgets ("
        "  category TEXT PRIMARY KEY,"
        "  amount INTEGER NOT NULL);");
}

void db_close(void)
{
    sqlite3_close(g_db);
    g_db = NULL;
}

const char *db_error(void)
{
    return sqlite3_errmsg(g_db);
}

int db_begin(void)     { return run_sql("BEGIN"); }
int db_commit(void)    { return run_sql("COMMIT"); }
void db_rollback(void) { run_sql("ROLLBACK"); }

/* 執行不需要回傳資料的敘述，並釋放 statement */
static int finish(sqlite3_stmt *stmt)
{
    int ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

/* 把 Record 的內容綁定到 SQL 的第 1~5 個 ?，避免 SQL injection */
static void bind_record(sqlite3_stmt *stmt, const Record *r)
{
    sqlite3_bind_text(stmt, 1, r->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int (stmt, 2, r->type);
    sqlite3_bind_text(stmt, 3, r->category, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int (stmt, 4, r->amount);
    sqlite3_bind_text(stmt, 5, r->note, -1, SQLITE_TRANSIENT);
}

int db_insert(const Record *record)
{
    sqlite3_stmt *stmt;
    const char *sql = "INSERT INTO records(date,type,category,amount,note)"
                      " VALUES(?,?,?,?,?)";

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    bind_record(stmt, record);
    return finish(stmt);
}

int db_update(const Record *record)
{
    sqlite3_stmt *stmt;
    const char *sql = "UPDATE records SET date=?,type=?,category=?,amount=?,note=?"
                      " WHERE id=?";

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    bind_record(stmt, record);
    sqlite3_bind_int(stmt, 6, record->id);
    return finish(stmt);
}

int db_delete(int id)
{
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(g_db, "DELETE FROM records WHERE id=?", -1, &stmt, NULL)
        != SQLITE_OK) return 0;
    sqlite3_bind_int(stmt, 1, id);
    return finish(stmt);
}

static void copy_column(char *out, size_t size, sqlite3_stmt *stmt, int column)
{
    const unsigned char *text = sqlite3_column_text(stmt, column);
    snprintf(out, size, "%s", text ? (const char *)text : "");
}

/* "2026-12" 這種月份字串，用來和 date 的前 7 個字比對 */
static void month_key(int year, int month, char out[16])
{
    snprintf(out, 16, "%04d-%02d", year, month);
}

int db_query_month(int year, int month, const char *keyword, Record **out)
{
    const char *sql =
        "SELECT id,date,type,category,amount,note FROM records"
        " WHERE substr(date,1,7)=?1"
        " AND (?2='' OR instr(note,?2)>0 OR instr(category,?2)>0)"
        " ORDER BY date DESC, id DESC";
    sqlite3_stmt *stmt;
    Record *list = NULL;
    int count = 0, capacity = 0, rc;
    char key[16];

    *out = NULL;
    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return -1;
    month_key(year, month, key);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, keyword, -1, SQLITE_TRANSIENT);

    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        Record *r;
        if (count == capacity) {            /* 空間不足就加倍 */
            int bigger = capacity == 0 ? 32 : capacity * 2;
            Record *grown = realloc(list, sizeof(Record) * (size_t)bigger);
            if (grown == NULL) { rc = SQLITE_NOMEM; break; }
            list = grown;
            capacity = bigger;
        }
        r = &list[count++];
        r->id     = sqlite3_column_int(stmt, 0);
        r->type   = sqlite3_column_int(stmt, 2);
        r->amount = sqlite3_column_int(stmt, 4);
        copy_column(r->date, sizeof r->date, stmt, 1);
        copy_column(r->category, sizeof r->category, stmt, 3);
        copy_column(r->note, sizeof r->note, stmt, 5);
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        free(list);
        return -1;
    }
    *out = list;
    return count;
}

int db_month_total(int year, int month, int type, long long *total)
{
    sqlite3_stmt *stmt;
    char key[16];
    int ok;

    *total = 0;
    if (sqlite3_prepare_v2(g_db,
            "SELECT COALESCE(SUM(amount),0) FROM records"
            " WHERE substr(date,1,7)=? AND type=?", -1, &stmt, NULL) != SQLITE_OK) return 0;
    month_key(year, month, key);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, type);
    ok = sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) *total = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    return ok;
}
int db_year_total(int year, int type, long long* total)
{
    sqlite3_stmt* stmt;
    char key[16];
    int ok;

    *total = 0;
    if (sqlite3_prepare_v2(g_db,
        "SELECT COALESCE(SUM(amount),0) FROM records"
        " WHERE substr(date,1,4)=? AND type=?", -1, &stmt, NULL) != SQLITE_OK) return 0;
    snprintf(key, 16, "%04d", year);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, type);
    ok = sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) *total = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    return ok;
}

int db_category_totals(int year, int month, CategoryTotal *out, int max_count)
{
    sqlite3_stmt *stmt;
    char key[16];
    int count = 0;

    if (sqlite3_prepare_v2(g_db,
            "SELECT category,SUM(amount) FROM records"
            " WHERE substr(date,1,7)=? AND type=0"
            " GROUP BY category ORDER BY SUM(amount) DESC", -1, &stmt, NULL)
        != SQLITE_OK) return -1;
    month_key(year, month, key);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    while (count < max_count && sqlite3_step(stmt) == SQLITE_ROW) {
        copy_column(out[count].category, CATEGORY_LEN, stmt, 0);
        out[count].total = sqlite3_column_int64(stmt, 1);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int db_set_budget(const char *category, int amount)
{
    sqlite3_stmt *stmt;
    const char *sql = amount > 0
        ? "INSERT OR REPLACE INTO budgets(category,amount) VALUES(?1,?2)"
        : "DELETE FROM budgets WHERE category=?1";

    if (sqlite3_prepare_v2(g_db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, category, -1, SQLITE_TRANSIENT);
    if (amount > 0) sqlite3_bind_int(stmt, 2, amount);
    return finish(stmt);
}

int db_get_budget(const char *category, int *amount)
{
    sqlite3_stmt *stmt;
    int rc;

    *amount = 0;
    if (sqlite3_prepare_v2(g_db, "SELECT amount FROM budgets WHERE category=?",
                           -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, category, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) *amount = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return rc == SQLITE_ROW || rc == SQLITE_DONE;
}
