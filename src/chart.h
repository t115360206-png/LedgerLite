/* chart.h - 用 Win32 GDI 繪製統計圖 */
#ifndef CHART_H
#define CHART_H

#include <windows.h>

typedef enum { CHART_PIE, CHART_TREND, CHART_BUDGET } ChartMode;

/* 把指定月份的圖表畫在 area 範圍內 */
void chart_draw(HDC dc, RECT area, ChartMode mode, int year, int month);

#endif
