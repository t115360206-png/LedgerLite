/* ledgerlib.c - 自訂函式庫的實作 */
#include "ledgerlib.h"
#include <stdlib.h>
#include <string.h>

/* ---------- 日期 ---------- */

int days_in_month(int year, int month)
{
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;

    if (month < 1 || month > 12) return 0;
    if (month == 2 && leap) return 29;
    return days[month - 1];
}

/* 檢查是否為 YYYY-MM-DD，而且真的有這一天 */
int is_valid_date(const char *text)
{
    int i, year, month, day;

    if (strlen(text) != 10) return 0;
    for (i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (text[i] != '-') return 0;
        } else if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
    }
    year  = atoi(text);
    month = atoi(text + 5);
    day   = atoi(text + 8);
    return year >= 1900 && day >= 1 && day <= days_in_month(year, month);
}

/* 用指標直接修改呼叫者的年、月；delta 可正可負 */
void shift_month(int *year, int *month, int delta)
{
    int total = *year * 12 + (*month - 1) + delta;
    *year  = total / 12;
    *month = total % 12 + 1;
}

/* ---------- 金額 ---------- */

/* 只接受 1 ~ MAX_AMOUNT 的整數，允許千分位逗號 */
int parse_amount(const char *text, int *out)
{
    long long value = 0;
    int digits = 0;

    while (*text != '\0') {
        if (*text >= '0' && *text <= '9') {
            value = value * 10 + (*text - '0');
            digits++;
            if (value > MAX_AMOUNT) return 0;
        } else if (*text != ',') {
            return 0;
        }
        text++;
    }
    if (digits == 0 || value == 0) return 0;
    *out = (int)value;
    return 1;
}

/* 轉成有千分位的字串，例如 -1234567 -> "-1,234,567" */
void format_money(long long value, char *out, size_t size)
{
    char digits[32], result[48];
    int len, i, pos = 0;
    int negative = value < 0;

    len = snprintf(digits, sizeof digits, "%lld", negative ? -value : value);
    if (negative) result[pos++] = '-';
    for (i = 0; i < len; i++) {
        if (i > 0 && (len - i) % 3 == 0) result[pos++] = ',';
        result[pos++] = digits[i];
    }
    result[pos] = '\0';
    snprintf(out, size, "%s", result);
}

/* ---------- 合併排序 ---------- */

/* 排序 records[left..right]：切成兩半，各自遞迴排序後再合併 */
static void merge_sort(Record *records, Record *temp, int left, int right,
                       RecordCompare compare)
{
    int mid, i, j, k;

    if (left >= right) return;              /* 終止條件：剩 0 或 1 筆 */

    mid = left + (right - left) / 2;
    merge_sort(records, temp, left, mid, compare);
    merge_sort(records, temp, mid + 1, right, compare);

    i = left;
    j = mid + 1;
    k = left;
    while (i <= mid && j <= right) {
        /* 用 <= 讓相等的資料維持原本順序（穩定排序） */
        if (compare(&records[i], &records[j]) <= 0) temp[k++] = records[i++];
        else                                        temp[k++] = records[j++];
    }
    while (i <= mid)   temp[k++] = records[i++];
    while (j <= right) temp[k++] = records[j++];
    for (k = left; k <= right; k++) records[k] = temp[k];
}

int sort_records(Record *records, int count, RecordCompare compare)
{
    Record *temp;

    if (count < 2) return 1;
    temp = malloc(sizeof(Record) * (size_t)count);
    if (temp == NULL) return 0;
    merge_sort(records, temp, 0, count - 1, compare);
    free(temp);
    return 1;
}

int compare_by_date(const Record *a, const Record *b)     { return strcmp(a->date, b->date); }
int compare_by_type(const Record *a, const Record *b)     { return a->type - b->type; }
int compare_by_category(const Record *a, const Record *b) { return strcmp(a->category, b->category); }
int compare_by_note(const Record *a, const Record *b)     { return strcmp(a->note, b->note); }

/* 收入視為正、支出視為負，排序結果才符合直覺 */
int compare_by_amount(const Record *a, const Record *b)
{
    int x = a->type == TYPE_INCOME ? a->amount : -a->amount;
    int y = b->type == TYPE_INCOME ? b->amount : -b->amount;
    return (x > y) - (x < y);
}

/* ---------- CSV ---------- */

/* read 指標往前讀、write 指標在原地寫回，不需要另外配置記憶體 */
int csv_split(char *line, char *fields[], int max_fields)
{
    char *read = line, *write = line;
    int count = 0;

    for (;;) {
        char end;

        if (count == max_fields) return -1;
        fields[count++] = write;

        if (*read == '"') {                 /* 有引號的欄位 */
            read++;
            for (;;) {
                if (*read == '\0') return -1;           /* 引號沒有結束 */
                if (*read == '"' && read[1] == '"') {   /* "" 代表一個 " */
                    *write++ = '"';
                    read += 2;
                } else if (*read == '"') {
                    read++;
                    break;
                } else {
                    *write++ = *read++;
                }
            }
        } else {
            while (*read != ',' && *read != '\0') *write++ = *read++;
        }

        end = *read;
        if (end != ',' && end != '\0') return -1;
        read++;
        *write++ = '\0';
        if (end == '\0') return count;
    }
}

/* 內容含有逗號或引號時，依 CSV 規則加上引號 */
void csv_write_field(FILE *fp, const char *text)
{
    if (strpbrk(text, ",\"") == NULL) {
        fputs(text, fp);
        return;
    }
    fputc('"', fp);
    for (; *text != '\0'; text++) {
        if (*text == '"') fputc('"', fp);
        fputc(*text, fp);
    }
    fputc('"', fp);
}
