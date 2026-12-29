/* test_ledger.c - 不開視窗，直接測試函式庫、資料庫與 CSV 模組 */
#include "../src/ledgerlib.h"
#include "../src/db.h"
#include "../src/csvio.h"
#include <stdlib.h>
#include <string.h>

static int g_failed = 0, g_total = 0;
#define CHECK(condition) do { \
    g_total++; \
    if (!(condition)) { g_failed++; printf("FAIL line %d: %s\n", __LINE__, #condition); } \
} while (0)

static void test_library(void)
{
    int year = 2026, month = 1, amount = 0, i;
    char text[48], line[] = "2026-12-01,\"a,b\",\"say \"\"hi\"\"\",,end";
    char bad[] = "\"abc";
    char *fields[5];
    Record records[50];

    CHECK(is_valid_date("2024-02-29"));
    CHECK(!is_valid_date("2026-02-29"));
    CHECK(!is_valid_date("2026-13-01"));
    CHECK(!is_valid_date("2026/12/01"));
    shift_month(&year, &month, -1);
    CHECK(year == 2025 && month == 12);
    shift_month(&year, &month, 14);
    CHECK(year == 2027 && month == 2);

    CHECK(parse_amount("1,234", &amount) && amount == 1234);
    CHECK(!parse_amount("0", &amount));
    CHECK(!parse_amount("", &amount));
    CHECK(!parse_amount("-5", &amount));
    CHECK(!parse_amount("99999999999999999999", &amount));
    format_money(-1234567, text, sizeof text);
    CHECK(strcmp(text, "-1,234,567") == 0);
    format_money(100, text, sizeof text);
    CHECK(strcmp(text, "100") == 0);

    CHECK(csv_split(line, fields, 5) == 5);
    CHECK(strcmp(fields[1], "a,b") == 0);
    CHECK(strcmp(fields[2], "say \"hi\"") == 0);
    CHECK(fields[3][0] == '\0' && strcmp(fields[4], "end") == 0);
    CHECK(csv_split(bad, fields, 5) == -1);

    memset(records, 0, sizeof records);
    for (i = 0; i < 50; i++) {
        records[i].id = i;
        records[i].type = TYPE_INCOME;
        records[i].amount = i * 37 % 10 + 1;
    }
    CHECK(sort_records(records, 50, compare_by_amount));
    for (i = 1; i < 50; i++) {
        CHECK(records[i - 1].amount <= records[i].amount);
        if (records[i - 1].amount == records[i].amount)
            CHECK(records[i - 1].id < records[i].id);       /* 穩定排序 */
    }
}

static void test_database(void)
{
    Record r = {0, "2026-12-05", TYPE_EXPENSE, "飲食", 120, "'); DROP TABLE records;--"};
    Record *list;
    CategoryTotal totals[8];
    long long total;
    int budget, added, skipped, count;
    FILE *fp;

    CHECK(db_open(":memory:"));
    CHECK(db_insert(&r));
    count = db_query_month(2026, 12, "", &list);
    CHECK(count == 1 && strcmp(list[0].note, r.note) == 0);
    r.id = list[0].id;
    free(list);
    r.amount = 200;
    CHECK(db_update(&r));
    CHECK(db_month_total(2026, 12, TYPE_EXPENSE, &total) && total == 200);
    CHECK(db_month_total(2026, 11, TYPE_EXPENSE, &total) && total == 0);
    CHECK(db_year_total(2026, TYPE_EXPENSE, &total) && total == 200);
    CHECK(db_category_totals(2026, 12, totals, 8) == 1 && totals[0].total == 200);
    CHECK(db_query_month(2026, 12, "沒有這個字", &list) == 0);
    free(list);

    CHECK(db_set_budget("飲食", 3000) && db_get_budget("飲食", &budget) && budget == 3000);
    CHECK(db_set_budget("飲食", 0) && db_get_budget("飲食", &budget) && budget == 0);

    /* 匯出後再匯入，內容要完全相同 */
    strcpy(r.note, "午餐, \"大\"份");
    CHECK(csv_export(L"test_tmp.csv", &r, 1));
    CHECK(db_delete(r.id));
    CHECK(csv_import(L"test_tmp.csv", &added, &skipped) && added == 1 && skipped == 0);
    count = db_query_month(2026, 12, "", &list);
    CHECK(count == 1 && strcmp(list[0].note, r.note) == 0 && list[0].amount == 200);
    free(list);

    /* 錯誤的資料行要略過 */
    fp = fopen("test_tmp.csv", "wb");
    fputs("2026-02-30,支出,飲食,10,x\n2026-12-01,支出,飲食,abc,x\n2026-12-01,支出,飲食,10,ok", fp);
    fclose(fp);
    CHECK(csv_import(L"test_tmp.csv", &added, &skipped) && added == 1 && skipped == 2);
    CHECK(!csv_import(L"no_such_file.csv", &added, &skipped));
    remove("test_tmp.csv");
    db_close();
}

int main(void)
{
    test_library();
    test_database();
    printf("%d checks, %d failed\n", g_total, g_failed);
    return g_failed != 0;
}
