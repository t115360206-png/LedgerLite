/* csvio.c - CSV 匯出與匯入的實作
 * 檔案格式：日期,類型,類別,金額,備註（UTF-8） */
#include "csvio.h"
#include "db.h"
#include <string.h>

#define LINE_SIZE 1024
#define FIELD_COUNT 5

static const char UTF8_BOM[] = "\xEF\xBB\xBF";  /* 讓 Excel 正確顯示中文 */

int csv_export(const wchar_t *path, const Record *records, int count)
{
    FILE *fp = _wfopen(path, L"wb");
    int i, ok;

    if (fp == NULL) return 0;
    fputs(UTF8_BOM, fp);
    fputs("日期,類型,類別,金額,備註\r\n", fp);
    for (i = 0; i < count; i++) {
        const Record *r = &records[i];
        fprintf(fp, "%s,%s,", r->date, r->type == TYPE_INCOME ? "收入" : "支出");
        csv_write_field(fp, r->category);
        fprintf(fp, ",%d,", r->amount);
        csv_write_field(fp, r->note);
        fputs("\r\n", fp);
    }
    ok = !ferror(fp);
    if (fclose(fp) != 0) ok = 0;
    return ok;
}

/* 把一行文字轉成 Record，任何欄位不合格就回傳 0 */
static int parse_record(char *line, Record *r)
{
    char *fields[FIELD_COUNT];

    if (csv_split(line, fields, FIELD_COUNT) != FIELD_COUNT) return 0;
    if (!is_valid_date(fields[0])) return 0;
    if (strcmp(fields[1], "收入") == 0)      r->type = TYPE_INCOME;
    else if (strcmp(fields[1], "支出") == 0) r->type = TYPE_EXPENSE;
    else return 0;
    if (fields[2][0] == '\0' || strlen(fields[2]) >= CATEGORY_LEN) return 0;
    if (!parse_amount(fields[3], &r->amount)) return 0;
    if (strlen(fields[4]) >= NOTE_LEN) return 0;

    r->id = 0;
    strcpy(r->date, fields[0]);
    strcpy(r->category, fields[2]);
    strcpy(r->note, fields[4]);
    return 1;
}

int csv_import(const wchar_t *path, int *added, int *skipped)
{
    char line[LINE_SIZE];
    FILE *fp;
    int first = 1, ok = 1;

    *added = *skipped = 0;
    fp = _wfopen(path, L"rb");
    if (fp == NULL) return 0;
    if (!db_begin()) { fclose(fp); return 0; }

    while (ok && fgets(line, sizeof line, fp) != NULL) {
        char *text = line;
        Record record;

        /* 這一行比緩衝區長：讀掉剩下的部分，整行略過 */
        if (strchr(line, '\n') == NULL && !feof(fp)) {
            int c;
            do { c = fgetc(fp); } while (c != '\n' && c != EOF);
            (*skipped)++;
            first = 0;
            continue;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (first) {
            first = 0;
            if (strncmp(text, UTF8_BOM, 3) == 0) text += 3;
            if (strncmp(text, "日期,", strlen("日期,")) == 0) continue;
        }
        if (*text == '\0') continue;

        if (!parse_record(text, &record)) (*skipped)++;
        else if (db_insert(&record))      (*added)++;
        else                              ok = 0;
    }
    if (ferror(fp)) ok = 0;
    fclose(fp);

    if (ok) ok = db_commit();
    if (!ok) { db_rollback(); *added = 0; }
    return ok;
}
