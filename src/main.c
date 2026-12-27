/* main.c - 主程式：Win32 視窗介面與操作流程 */
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "ledgerlib.h"
#include "db.h"
#include "csvio.h"
#include "chart.h"

#ifdef _MSC_VER     /* Visual Studio：指定要連結的函式庫與新版控制項外觀 */
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

enum {
    ID_DATE = 100, ID_TYPE, ID_CATEGORY, ID_AMOUNT, ID_NOTE,
    ID_ADD, ID_UPDATE, ID_DELETE,
    ID_PREV, ID_NEXT, ID_SEARCH, ID_LIST,
    ID_PIE, ID_TREND, ID_BUDGET,
    ID_BUDGET_CATEGORY, ID_BUDGET_AMOUNT, ID_BUDGET_SAVE,
    ID_EXPORT, ID_IMPORT
};

#define CLIENT_W 1100
#define CLIENT_H 660

/* 類別清單：第一維是類型（支出 / 收入） */
#define MAX_CATEGORIES 8
static const wchar_t *CATEGORIES[2][MAX_CATEGORIES] = {
    {L"飲食", L"交通", L"娛樂", L"購物", L"居住", L"醫療", L"教育", L"其他"},
    {L"薪資", L"獎金", L"零用錢", L"投資", L"其他", NULL, NULL, NULL}
};

static HWND g_window, g_list;
static HFONT g_font, g_big_font;
static Record *g_records = NULL;        /* 目前列表顯示的紀錄（動態陣列） */
static int g_count = 0;
static int g_year, g_month;
static int g_sort_column = 0, g_sort_descending = 1;
static ChartMode g_chart = CHART_PIE;
static const RECT CHART_AREA = {640, 150, 1085, 540};

/* ---------- 小工具 ---------- */

static HWND item(int id) { return GetDlgItem(g_window, id); }

static void to_wide(const char *text, wchar_t *out, int size)
{
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, out, size) == 0) out[0] = L'\0';
}

static void get_text(int id, char *out, int size)
{
    wchar_t text[NOTE_LEN];
    GetWindowTextW(item(id), text, NOTE_LEN);
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, out, size, NULL, NULL) == 0) out[0] = '\0';
}

static void show_error(const wchar_t *message)
{
    MessageBoxW(g_window, message, L"記帳小管家", MB_OK | MB_ICONWARNING);
}

static void show_db_error(void)
{
    wchar_t detail[256], text[320];
    to_wide(db_error(), detail, 256);
    swprintf(text, 320, L"資料庫發生錯誤：%ls", detail);
    show_error(text);
}

/* ---------- 列表 ---------- */

static void sort_list(void)
{
    RecordCompare compare;
    int i;

    switch (g_sort_column) {
    case 1:  compare = compare_by_type;     break;
    case 2:  compare = compare_by_category; break;
    case 3:  compare = compare_by_amount;   break;
    case 4:  compare = compare_by_note;     break;
    default: compare = compare_by_date;     break;
    }
    if (!sort_records(g_records, g_count, compare)) {
        show_error(L"記憶體不足，無法排序。");
        return;
    }
    if (g_sort_descending) {                /* 遞減：頭尾交換 */
        for (i = 0; i < g_count / 2; i++) {
            Record temp = g_records[i];
            g_records[i] = g_records[g_count - 1 - i];
            g_records[g_count - 1 - i] = temp;
        }
    }
}

static void fill_list(void)
{
    int i;

    SendMessageW(g_list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_list);
    for (i = 0; i < g_count; i++) {
        const Record *r = &g_records[i];
        wchar_t text[NOTE_LEN];
        char money[48];
        LVITEMW row = {0};

        to_wide(r->date, text, NOTE_LEN);
        row.mask = LVIF_TEXT;
        row.iItem = i;
        row.pszText = text;
        SendMessageW(g_list, LVM_INSERTITEMW, 0, (LPARAM)&row);

        row.iSubItem = 1;
        row.pszText = r->type == TYPE_INCOME ? L"收入" : L"支出";
        SendMessageW(g_list, LVM_SETITEMTEXTW, i, (LPARAM)&row);

        row.iSubItem = 2;
        row.pszText = text;
        to_wide(r->category, text, NOTE_LEN);
        SendMessageW(g_list, LVM_SETITEMTEXTW, i, (LPARAM)&row);

        row.iSubItem = 3;
        format_money(r->type == TYPE_INCOME ? r->amount : -(long long)r->amount,
                     money, sizeof money);
        to_wide(money, text, NOTE_LEN);
        SendMessageW(g_list, LVM_SETITEMTEXTW, i, (LPARAM)&row);

        row.iSubItem = 4;
        to_wide(r->note, text, NOTE_LEN);
        SendMessageW(g_list, LVM_SETITEMTEXTW, i, (LPARAM)&row);
    }
    SendMessageW(g_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_window, NULL, FALSE);
}

/* 重新讀取目前月份的資料並更新畫面 */
static void refresh(void)
{
    char keyword[NOTE_LEN];
    Record *loaded;
    int count;

    get_text(ID_SEARCH, keyword, sizeof keyword);
    count = db_query_month(g_year, g_month, keyword, &loaded);
    if (count < 0) { show_db_error(); return; }
    free(g_records);
    g_records = loaded;
    g_count = count;
    sort_list();
    fill_list();
}

static int selected_index(void)
{
    return (int)SendMessageW(g_list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
}

/* ---------- 輸入欄位 ---------- */

static void fill_categories(int type)
{
    int i;
    SendMessageW(item(ID_CATEGORY), CB_RESETCONTENT, 0, 0);
    for (i = 0; i < MAX_CATEGORIES && CATEGORIES[type][i] != NULL; i++)
        SendMessageW(item(ID_CATEGORY), CB_ADDSTRING, 0, (LPARAM)CATEGORIES[type][i]);
    SendMessageW(item(ID_CATEGORY), CB_SETCURSEL, 0, 0);
}

/* 讀取輸入欄位並檢查，成功時寫入 *r */
static int read_form(Record *r)
{
    SYSTEMTIME date;
    char amount[64];

    memset(r, 0, sizeof *r);
    SendMessageW(item(ID_DATE), DTM_GETSYSTEMTIME, 0, (LPARAM)&date);
    snprintf(r->date, sizeof r->date, "%04u-%02u-%02u",
             (unsigned)date.wYear % 10000u, (unsigned)date.wMonth % 100u,
             (unsigned)date.wDay % 100u);
    r->type = (int)SendMessageW(item(ID_TYPE), CB_GETCURSEL, 0, 0);
    get_text(ID_CATEGORY, r->category, sizeof r->category);
    get_text(ID_AMOUNT, amount, sizeof amount);
    get_text(ID_NOTE, r->note, sizeof r->note);

    if (!parse_amount(amount, &r->amount)) {
        show_error(L"金額請輸入 1 到 999,999,999 的整數。");
        SetFocus(item(ID_AMOUNT));
        return 0;
    }
    return 1;
}

/* 選取列表的某一筆時，把內容放回輸入欄位 */
static void load_form(const Record *r)
{
    SYSTEMTIME date = {0};
    wchar_t text[NOTE_LEN];

    date.wYear  = (WORD)atoi(r->date);
    date.wMonth = (WORD)atoi(r->date + 5);
    date.wDay   = (WORD)atoi(r->date + 8);
    SendMessageW(item(ID_DATE), DTM_SETSYSTEMTIME, GDT_VALID, (LPARAM)&date);
    SendMessageW(item(ID_TYPE), CB_SETCURSEL, r->type, 0);
    fill_categories(r->type);
    to_wide(r->category, text, NOTE_LEN);
    if (SendMessageW(item(ID_CATEGORY), CB_SELECTSTRING, (WPARAM)-1, (LPARAM)text) == CB_ERR) {
        /* 匯入的資料可能有清單外的類別 */
        LRESULT index = SendMessageW(item(ID_CATEGORY), CB_ADDSTRING, 0, (LPARAM)text);
        SendMessageW(item(ID_CATEGORY), CB_SETCURSEL, (WPARAM)index, 0);
    }
    swprintf(text, NOTE_LEN, L"%d", r->amount);
    SetWindowTextW(item(ID_AMOUNT), text);
    to_wide(r->note, text, NOTE_LEN);
    SetWindowTextW(item(ID_NOTE), text);
}

/* ---------- 按鈕動作 ---------- */

/* 新增或修改支出後，超過預算就提醒 */
static void warn_if_over_budget(const Record *r)
{
    CategoryTotal totals[16];
    int year = atoi(r->date), month = atoi(r->date + 5);
    int i, count, budget;

    if (r->type != TYPE_EXPENSE) return;
    if (!db_get_budget(r->category, &budget) || budget == 0) return;
    count = db_category_totals(year, month, totals, 16);
    for (i = 0; i < count; i++) {
        if (strcmp(totals[i].category, r->category) == 0 && totals[i].total > budget) {
            char over[48];
            wchar_t name[CATEGORY_LEN], money[48], text[160];
            format_money(totals[i].total - budget, over, sizeof over);
            to_wide(over, money, 48);
            to_wide(r->category, name, CATEGORY_LEN);
            swprintf(text, 160, L"%d 月的「%ls」已經超過預算 %ls 元。", month, name, money);
            show_error(text);
            return;
        }
    }
}

static void save_record(int updating)
{
    Record r;
    int index = selected_index();

    if (updating && index < 0) { show_error(L"請先在列表選取要修改的紀錄。"); return; }
    if (!read_form(&r)) return;
    if (updating) r.id = g_records[index].id;
    if (!(updating ? db_update(&r) : db_insert(&r))) { show_db_error(); return; }

    g_year  = atoi(r.date);                 /* 跳到這筆紀錄所在的月份 */
    g_month = atoi(r.date + 5);
    SetWindowTextW(item(ID_AMOUNT), L"");
    SetWindowTextW(item(ID_NOTE), L"");
    refresh();
    warn_if_over_budget(&r);
}

static void delete_record(void)
{
    int index = selected_index();

    if (index < 0) { show_error(L"請先在列表選取要刪除的紀錄。"); return; }
    if (MessageBoxW(g_window, L"確定要刪除這筆紀錄嗎？", L"記帳小管家",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    if (!db_delete(g_records[index].id)) { show_db_error(); return; }
    refresh();
}

static void save_budget(void)
{
    char category[CATEGORY_LEN], text[64];
    int amount = 0;

    get_text(ID_BUDGET_CATEGORY, category, sizeof category);
    get_text(ID_BUDGET_AMOUNT, text, sizeof text);
    if (strcmp(text, "0") != 0 && !parse_amount(text, &amount)) {
        show_error(L"預算請輸入整數；輸入 0 可以取消預算。");
        return;
    }
    if (!db_set_budget(category, amount)) { show_db_error(); return; }
    SetWindowTextW(item(ID_BUDGET_AMOUNT), L"");
    g_chart = CHART_BUDGET;
    InvalidateRect(g_window, NULL, FALSE);
}

static void export_file(void)
{
    wchar_t path[MAX_PATH], text[80];
    OPENFILENAMEW dialog = {0};

    swprintf(path, MAX_PATH, L"ledger_%d_%02d.csv", g_year, g_month);
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = g_window;
    dialog.lpstrFilter = L"CSV 檔案\0*.csv\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"csv";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) return;     /* 使用者按取消 */
    if (!csv_export(path, g_records, g_count)) {
        show_error(L"無法寫入檔案，請確認檔案沒有被其他程式開啟。");
        return;
    }
    swprintf(text, 80, L"已匯出目前列表的 %d 筆紀錄。", g_count);
    MessageBoxW(g_window, text, L"匯出完成", MB_OK | MB_ICONINFORMATION);
}

static void import_file(void)
{
    wchar_t path[MAX_PATH] = L"", text[120];
    OPENFILENAMEW dialog = {0};
    int added, skipped;

    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = g_window;
    dialog.lpstrFilter = L"CSV 檔案\0*.csv\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    if (MessageBoxW(g_window, L"檔案內容會加到現有資料中，重複匯入同一個檔案會產生重複的紀錄。\n要繼續嗎？",
                    L"匯入 CSV", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    if (!csv_import(path, &added, &skipped)) {
        show_error(L"匯入失敗，資料沒有變動。");
        return;
    }
    refresh();
    swprintf(text, 120, L"新增 %d 筆，略過 %d 行格式不正確的資料。", added, skipped);
    MessageBoxW(g_window, text, L"匯入完成", MB_OK | MB_ICONINFORMATION);
}

/* ---------- 建立畫面 ---------- */

static HWND add_control(const wchar_t *class_name, const wchar_t *text, DWORD style,
                        int x, int y, int w, int h, int id)
{
    HWND control = CreateWindowExW(0, class_name, text, WS_CHILD | WS_VISIBLE | style,
                                   x, y, w, h, g_window, (HMENU)(INT_PTR)id,
                                   GetModuleHandleW(NULL), NULL);
    SendMessageW(control, WM_SETFONT, (WPARAM)g_font, TRUE);
    return control;
}

static void add_label(const wchar_t *text, int x, int y, int w)
{
    add_control(L"STATIC", text, SS_LEFT, x, y, w, 22, -1);
}

static void add_button(const wchar_t *text, int x, int y, int w, int id)
{
    add_control(L"BUTTON", text, WS_TABSTOP | BS_PUSHBUTTON, x, y, w, 30, id);
}

static void create_controls(void)
{
    static const wchar_t *columns[] = {L"日期", L"類型", L"類別", L"金額", L"備註"};
    static const int widths[] = {105, 60, 80, 110, 230};
    const DWORD combo = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
    const DWORD edit = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
    int i;

    /* 第一列：輸入欄位 */
    add_label(L"日期", 15, 12, 60);
    add_control(DATETIMEPICK_CLASSW, L"", WS_TABSTOP | DTS_SHORTDATECENTURYFORMAT, 15, 34, 130, 28, ID_DATE);
    add_label(L"類型", 155, 12, 60);
    add_control(L"COMBOBOX", L"", combo, 155, 34, 80, 200, ID_TYPE);
    add_label(L"類別", 245, 12, 60);
    add_control(L"COMBOBOX", L"", combo, 245, 34, 100, 300, ID_CATEGORY);
    add_label(L"金額（元）", 355, 12, 90);
    add_control(L"EDIT", L"", edit | ES_NUMBER, 355, 34, 110, 28, ID_AMOUNT);
    add_label(L"備註", 475, 12, 60);
    add_control(L"EDIT", L"", edit, 475, 34, 330, 28, ID_NOTE);
    add_button(L"新增", 820, 33, 80, ID_ADD);
    add_button(L"修改", 910, 33, 80, ID_UPDATE);
    add_button(L"刪除", 1000, 33, 85, ID_DELETE);

    /* 第二列：月份切換與搜尋 */
    add_button(L"<", 15, 92, 36, ID_PREV);
    add_button(L">", 171, 92, 36, ID_NEXT);

    /* 左側：列表 */
    g_list = add_control(WC_LISTVIEWW, L"", WS_TABSTOP | WS_BORDER | LVS_REPORT |
                         LVS_SINGLESEL | LVS_SHOWSELALWAYS, 15, 150, 610, 450, ID_LIST);
    SendMessageW(g_list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    for (i = 0; i < 5; i++) {
        LVCOLUMNW column = {0};
        column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        column.fmt = i == 3 ? LVCFMT_RIGHT : LVCFMT_LEFT;
        column.cx = widths[i];
        column.pszText = (wchar_t *)columns[i];
        SendMessageW(g_list, LVM_INSERTCOLUMNW, i, (LPARAM)&column);
    }
    add_label(L"搜尋", 15, 618, 40);
    add_control(L"EDIT", L"", edit, 58, 614, 220, 28, ID_SEARCH);
    add_button(L"匯入 CSV", 415, 613, 100, ID_IMPORT);
    add_button(L"匯出 CSV", 525, 613, 100, ID_EXPORT);

    /* 右側：圖表切換與預算設定 */
    add_button(L"支出分布", 640, 560, 140, ID_PIE);
    add_button(L"近六個月", 792, 560, 140, ID_TREND);
    add_button(L"預算進度", 945, 560, 140, ID_BUDGET);
    add_label(L"每月預算", 640, 618, 75);
    add_control(L"COMBOBOX", L"", combo, 718, 614, 100, 300, ID_BUDGET_CATEGORY);
    add_control(L"EDIT", L"", edit | ES_NUMBER, 828, 614, 120, 28, ID_BUDGET_AMOUNT);
    add_button(L"儲存預算", 960, 613, 125, ID_BUDGET_SAVE);

    SendMessageW(item(ID_TYPE), CB_ADDSTRING, 0, (LPARAM)L"支出");
    SendMessageW(item(ID_TYPE), CB_ADDSTRING, 0, (LPARAM)L"收入");
    SendMessageW(item(ID_TYPE), CB_SETCURSEL, 0, 0);
    fill_categories(TYPE_EXPENSE);
    for (i = 0; i < MAX_CATEGORIES; i++)
        SendMessageW(item(ID_BUDGET_CATEGORY), CB_ADDSTRING, 0, (LPARAM)CATEGORIES[TYPE_EXPENSE][i]);
    SendMessageW(item(ID_BUDGET_CATEGORY), CB_SETCURSEL, 0, 0);
    SendMessageW(item(ID_AMOUNT), EM_SETLIMITTEXT, 9, 0);
    SendMessageW(item(ID_BUDGET_AMOUNT), EM_SETLIMITTEXT, 9, 0);
    SendMessageW(item(ID_NOTE), EM_SETLIMITTEXT, 80, 0);    /* 80 個中文字 = 240 bytes */
    SendMessageW(item(ID_SEARCH), EM_SETLIMITTEXT, 40, 0);
}

/* ---------- 繪圖 ---------- */

static void paint_summary(HDC dc)
{
    static const wchar_t *names[] = {L"收入", L"支出", L"結餘"};
    static const COLORREF colors[] = {RGB(40, 125, 90), RGB(185, 60, 72), RGB(37, 80, 130)};
    long long values[3];
    wchar_t text[96], money[48];
    char number[48];
    RECT box = {51, 92, 171, 122};
    int i;

    db_month_total(g_year, g_month, TYPE_INCOME, &values[0]);
    db_month_total(g_year, g_month, TYPE_EXPENSE, &values[1]);
    values[2] = values[0] - values[1];

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_big_font);
    SetTextColor(dc, RGB(40, 45, 55));
    swprintf(text, 96, L"%d 年 %d 月", g_year, g_month);
    DrawTextW(dc, text, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    for (i = 0; i < 3; i++) {
        format_money(values[i], number, sizeof number);
        to_wide(number, money, 48);
        swprintf(text, 96, L"%ls  %ls 元", names[i], money);
        SetRect(&box, 260 + i * 275, 92, 260 + i * 275 + 270, 122);
        SetTextColor(dc, colors[i]);
        DrawTextW(dc, text, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

/* 先畫在記憶體，再一次貼到視窗，避免閃爍（雙緩衝） */
static void paint(HWND window)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(window, &ps);
    HDC memory = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, CLIENT_W, CLIENT_H);
    HGDIOBJ old_bitmap = SelectObject(memory, bitmap);
    HGDIOBJ old_font = SelectObject(memory, g_font);
    RECT all = {0, 0, CLIENT_W, CLIENT_H};

    FillRect(memory, &all, GetSysColorBrush(COLOR_BTNFACE));
    paint_summary(memory);
    SelectObject(memory, g_font);
    FillRect(memory, &CHART_AREA, (HBRUSH)GetStockObject(WHITE_BRUSH));
    chart_draw(memory, CHART_AREA, g_chart, g_year, g_month);
    BitBlt(dc, 0, 0, CLIENT_W, CLIENT_H, memory, 0, 0, SRCCOPY);

    SelectObject(memory, old_font);
    SelectObject(memory, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(window, &ps);
}

/* ---------- 訊息處理 ---------- */

static void on_command(int id, int code)
{
    switch (id) {
    case ID_ADD:     save_record(0);   break;
    case ID_UPDATE:  save_record(1);   break;
    case ID_DELETE:  delete_record();  break;
    case ID_PREV:    shift_month(&g_year, &g_month, -1); refresh(); break;
    case ID_NEXT:    shift_month(&g_year, &g_month, 1);  refresh(); break;
    case ID_PIE:     g_chart = CHART_PIE;    InvalidateRect(g_window, NULL, FALSE); break;
    case ID_TREND:   g_chart = CHART_TREND;  InvalidateRect(g_window, NULL, FALSE); break;
    case ID_BUDGET:  g_chart = CHART_BUDGET; InvalidateRect(g_window, NULL, FALSE); break;
    case ID_BUDGET_SAVE: save_budget(); break;
    case ID_EXPORT:  export_file();    break;
    case ID_IMPORT:  import_file();    break;
    case ID_SEARCH:
        if (code == EN_CHANGE) refresh();
        break;
    case ID_TYPE:
        if (code == CBN_SELCHANGE)
            fill_categories((int)SendMessageW(item(ID_TYPE), CB_GETCURSEL, 0, 0));
        break;
    }
}

static void on_list_notify(const NMHDR *header)
{
    const NMLISTVIEW *info = (const NMLISTVIEW *)header;

    if (header->code == LVN_COLUMNCLICK) {
        /* 點同一欄就反轉順序，點不同欄則由小到大 */
        g_sort_descending = info->iSubItem == g_sort_column ? !g_sort_descending : 0;
        g_sort_column = info->iSubItem;
        sort_list();
        fill_list();
    } else if (header->code == LVN_ITEMCHANGED && (info->uNewState & LVIS_SELECTED)
               && info->iItem >= 0 && info->iItem < g_count) {
        load_form(&g_records[info->iItem]);
    }
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_CREATE:
        g_window = window;
        create_controls();
        return 0;
    case WM_COMMAND:
        on_command(LOWORD(wparam), HIWORD(wparam));
        return 0;
    case WM_NOTIFY:
        if (((NMHDR *)lparam)->idFrom == ID_LIST) on_list_notify((NMHDR *)lparam);
        return 0;
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;                           /* paint() 會畫滿整個視窗 */
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

/* 資料庫放在執行檔旁邊，路徑轉成 SQLite 需要的 UTF-8 */
static int open_database(void)
{
    wchar_t path[MAX_PATH];
    char utf8[MAX_PATH * 3];
    wchar_t *slash;

    GetModuleFileNameW(NULL, path, MAX_PATH - 16);
    slash = wcsrchr(path, L'\\');
    wcscpy(slash != NULL ? slash + 1 : path, L"ledger.db");
    WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, sizeof utf8, NULL, NULL);
    return db_open(utf8);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    WNDCLASSW wc = {0};
    INITCOMMONCONTROLSEX controls = {sizeof controls, ICC_LISTVIEW_CLASSES | ICC_DATE_CLASSES};
    RECT size = {0, 0, CLIENT_W, CLIENT_H};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    SYSTEMTIME now;
    MSG message;

    (void)previous;
    (void)command;
    InitCommonControlsEx(&controls);
    if (!open_database()) {
        show_db_error();
        return 1;
    }
    GetLocalTime(&now);
    g_year = now.wYear;
    g_month = now.wMonth;
    g_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                         CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");
    g_big_font = CreateFontW(-18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");

    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
    wc.lpszClassName = L"LedgerLiteWindow";
    if (!RegisterClassW(&wc)) return 1;

    AdjustWindowRect(&size, style, FALSE);
    if (CreateWindowW(wc.lpszClassName, L"記帳小管家", style, CW_USEDEFAULT, CW_USEDEFAULT,
                      size.right - size.left, size.bottom - size.top,
                      NULL, NULL, instance, NULL) == NULL) return 1;
    refresh();
    ShowWindow(g_window, show);

    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_window, &message)) {    /* 支援 Tab 切換欄位 */
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    free(g_records);
    db_close();
    DeleteObject(g_font);
    DeleteObject(g_big_font);
    return 0;
}
