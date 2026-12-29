/* chart.c - 圓餅圖、近六個月趨勢、預算進度條 */
#include "chart.h"
#include "db.h"
#include <math.h>
#include <string.h>
#include <wchar.h>

#define MAX_SLICES 16
#define TREND_MONTHS 6
#define PI 3.14159265358979323846

static const COLORREF PALETTE[] = {
    RGB(37, 99, 160),  RGB(230, 130, 50),  RGB(60, 150, 110), RGB(200, 80, 90),
    RGB(130, 100, 170), RGB(150, 115, 80), RGB(70, 170, 190), RGB(130, 135, 145)
};
#define PALETTE_SIZE ((int)(sizeof PALETTE / sizeof PALETTE[0]))

static const COLORREF COLOR_TEXT    = RGB(40, 45, 55);
static const COLORREF COLOR_MUTED   = RGB(110, 118, 130);
static const COLORREF COLOR_TRACK   = RGB(229, 232, 237);
static const COLORREF COLOR_INCOME  = RGB(60, 150, 110);
static const COLORREF COLOR_EXPENSE = RGB(200, 80, 90);

static void draw_text(HDC dc, int left, int top, int right, const wchar_t *text,
                      UINT align, COLORREF color)
{
    RECT box;
    SetRect(&box, left, top, right, top + 24);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &box, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

static void fill_box(HDC dc, int left, int top, int right, int bottom, COLORREF color)
{
    RECT box;
    HBRUSH brush = CreateSolidBrush(color);
    SetRect(&box, left, top, right, bottom);
    FillRect(dc, &box, brush);
    DeleteObject(brush);
}

static void to_wide(const char *text, wchar_t *out, int size)
{
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, out, size) == 0) out[0] = L'\0';
}

static void money_text(long long value, wchar_t *out, int size)
{
    char text[48];
    format_money(value, text, sizeof text);
    to_wide(text, out, size);
}

/* ---------- 圓餅圖 ---------- */
static void draw_pie(HDC dc, RECT area, int year, int month)
{
    CategoryTotal items[MAX_SLICES];
    int count = db_category_totals(year, month, items, MAX_SLICES);
    int radius = 105, cx = area.left + 125, cy = area.top + 175;
    int i, legend_y = area.top + 60;
    long long total = 0;
    double angle = PI / 2;                  /* 從 12 點鐘方向開始 */

    if (count <= 0) {
        draw_text(dc, area.left, area.top + 150, area.right, L"這個月還沒有支出",
                  DT_CENTER, COLOR_MUTED);
        return;
    }
    for (i = 0; i < count; i++) total += items[i].total;

    for (i = 0; i < count; i++) {
        double share = (double)items[i].total / (double)total;
        double next = angle - share * 2 * PI;       /* 順時針 */
        COLORREF color = PALETTE[i % PALETTE_SIZE];
        HBRUSH brush = CreateSolidBrush(color);
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
        HGDIOBJ old_brush = SelectObject(dc, brush), old_pen = SelectObject(dc, pen);
        wchar_t name[CATEGORY_LEN], money[48], line[128];

        if (count == 1) {
            Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
        } else {
            /* Pie() 以逆時針繪製，所以起點給 next、終點給 angle。
             * 端點放在 1000 倍遠處，小扇形的角度才不會被整數座標影響 */
            int x1 = cx + (int)(cos(next) * 1000 * radius);
            int y1 = cy - (int)(sin(next) * 1000 * radius);
            int x2 = cx + (int)(cos(angle) * 1000 * radius);
            int y2 = cy - (int)(sin(angle) * 1000 * radius);
            if (share * 2 * PI * radius >= 1.0)     /* 不到 1 像素就不畫 */
                Pie(dc, cx - radius, cy - radius, cx + radius, cy + radius,
                    x1, y1, x2, y2);
        }
        SelectObject(dc, old_brush);
        SelectObject(dc, old_pen);
        DeleteObject(brush);
        DeleteObject(pen);
        angle = next;

        to_wide(items[i].category, name, CATEGORY_LEN);
        money_text(items[i].total, money, 48);
        swprintf(line, 128, L"%ls  %.1f%%", name, share * 100);
        fill_box(dc, area.left + 255, legend_y + 6, area.left + 267, legend_y + 18, color);
        draw_text(dc, area.left + 275, legend_y, area.right, line, DT_LEFT, COLOR_TEXT);
        draw_text(dc, area.left + 275, legend_y, area.right - 10, money, DT_RIGHT, COLOR_TEXT);
        legend_y += 28;
    }
    wchar_t money[48], line[96];
    money_text(total, money, 48);
    swprintf(line, 96, L"支出合計  %ls 元", money);
    draw_text(dc, area.left + 250, legend_y + 8, area.right - 10, line, DT_RIGHT, COLOR_TEXT);
}

/* ---------- 近六個月收支 ---------- */
static void draw_trend(HDC dc, RECT area, int year, int month)
{
    long long totals[TREND_MONTHS][2];
    long long highest = 1;
    int i, type;
    int base = area.bottom - 50, height = base - area.top - 80;
    int slot = (area.right - area.left) / TREND_MONTHS;

    for (i = 0; i < TREND_MONTHS; i++) {
        int y = year, m = month;
        shift_month(&y, &m, i - (TREND_MONTHS - 1));
        for (type = 0; type < 2; type++) {
            db_month_total(y, m, type, &totals[i][type]);
            if (totals[i][type] > highest) highest = totals[i][type];
        }
    }

    fill_box(dc, area.left + 10, area.top + 46, area.left + 22, area.top + 58, COLOR_INCOME);
    draw_text(dc, area.left + 28, area.top + 40, area.left + 80, L"收入", DT_LEFT, COLOR_TEXT);
    fill_box(dc, area.left + 90, area.top + 46, area.left + 102, area.top + 58, COLOR_EXPENSE);
    draw_text(dc, area.left + 108, area.top + 40, area.left + 160, L"支出", DT_LEFT, COLOR_TEXT);

    for (i = 0; i < TREND_MONTHS; i++) {
        int y = year, m = month, x = area.left + slot * i;
        wchar_t label[32];

        shift_month(&y, &m, i - (TREND_MONTHS - 1));
        for (type = 0; type < 2; type++) {
            int bar = (int)(totals[i][type] * height / highest);
            /* 收入在左、支出在右 */
            int left = x + slot / 2 + (type == TYPE_INCOME ? -22 : 2);
            fill_box(dc, left, base - bar, left + 20, base,
                     type == TYPE_INCOME ? COLOR_INCOME : COLOR_EXPENSE);
        }
        swprintf(label, 32, L"%d/%02d", y, m);
        draw_text(dc, x, base + 6, x + slot, label, DT_CENTER, COLOR_MUTED);
    }
    fill_box(dc, area.left, base, area.right, base + 1, COLOR_MUTED);
    {
        wchar_t money[48], text[80];
        money_text(highest, money, 48);
        swprintf(text, 80, L"最高 %ls 元", money);
        draw_text(dc, area.left, area.top + 40, area.right - 10, text, DT_RIGHT, COLOR_MUTED);
    }
}

/* ---------- 預算進度 ---------- */
static void draw_budget(HDC dc, RECT area, int year, int month)
{
    static const char *categories[] = {
        "飲食", "交通", "娛樂", "購物", "居住", "醫療", "教育", "其他"
    };
    CategoryTotal spent[MAX_SLICES];
    int count = db_category_totals(year, month, spent, MAX_SLICES);
    int i, j, y = area.top + 42, shown = 0;

    for (i = 0; i < 8; i++) {
        int budget, width = area.right - area.left - 20;
        long long used = 0;
        double ratio;
        COLORREF color;
        wchar_t name[CATEGORY_LEN], a[48], b[48], text[160];

        if (!db_get_budget(categories[i], &budget) || budget == 0) continue;
        for (j = 0; j < count; j++)
            if (strcmp(spent[j].category, categories[i]) == 0) used = spent[j].total;

        ratio = (double)used / budget;
        if (ratio > 1.0)       color = COLOR_EXPENSE;
        else if (ratio >= 0.8) color = RGB(230, 150, 40);
        else                   color = COLOR_INCOME;

        to_wide(categories[i], name, CATEGORY_LEN);
        money_text(used, a, 48);
        money_text(budget, b, 48);
        draw_text(dc, area.left + 10, y, area.right, name, DT_LEFT, COLOR_TEXT);
        swprintf(text, 160, L"%ls / %ls 元（%.0f%%）%ls", a, b, ratio * 100,
                 ratio > 1.0 ? L"超支" : L"");
        draw_text(dc, area.left, y, area.right - 10, text, DT_RIGHT,
                  ratio > 1.0 ? COLOR_EXPENSE : COLOR_TEXT);
        fill_box(dc, area.left + 10, y + 25, area.left + 10 + width, y + 33, COLOR_TRACK);
        fill_box(dc, area.left + 10, y + 25,
                 area.left + 10 + (int)(width * (ratio > 1.0 ? 1.0 : ratio)), y + 33, color);
        y += 40;
        shown++;
    }
    if (shown == 0)
        draw_text(dc, area.left, area.top + 150, area.right,
                  L"還沒有設定預算，請在下方設定", DT_CENTER, COLOR_MUTED);
}

void chart_draw(HDC dc, RECT area, ChartMode mode, int year, int month)
{
    wchar_t title[64];

    SetBkMode(dc, TRANSPARENT);
    switch (mode) {
    case CHART_PIE:
        swprintf(title, 64, L"%d 年 %d 月支出分布", year, month);
        draw_pie(dc, area, year, month);
        break;
    case CHART_TREND:
        swprintf(title, 64, L"近六個月收支");
        draw_trend(dc, area, year, month);
        break;
    case CHART_BUDGET:
        swprintf(title, 64, L"%d 年 %d 月預算使用狀況", year, month);
        draw_budget(dc, area, year, month);
        break;
    default:
        return;
    }
    draw_text(dc, area.left + 10, area.top + 8, area.right, title, DT_LEFT, COLOR_TEXT);
}
