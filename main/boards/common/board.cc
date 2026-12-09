#include "board.h"

#include "base_display.h"
#ifdef XIAOKE_PREVIEW_ELEMENTS
#include <algorithm>
#include "preview_elements.hpp"
#include "text_metrics.hpp"
#include "heading.hpp"
#endif
#ifndef HOST_TEST
#include "wifi_manager.h"
#endif

Board &Board::GetInstance()
{
    static Board *instance = create_board();
    return *instance;
}

void Board::DisplayInit() { base_display_init(); }
void Board::DisplayClear(uint16_t color) { base_display_clear(color); }
#if XIAOKE_CARD_ARTWORK
bool Board::DisplayAppThumbnail(int x, int y, int side, const CardIcon &art) {
    return base_display_app_thumbnail(x, y, side, art);
}
#endif
void Board::DisplayRect(int x, int y, int width, int height, uint16_t color)
{
    base_display_rect(x, y, width, height, color);
}
void Board::DisplayRoundedRect(int x, int y, int width, int height, int radius,
                               uint16_t color, uint16_t background)
{
    base_display_rounded_rect(x, y, width, height, radius, color, background);
}
void Board::DisplayProgressRing(int x, int y, int diameter, int percent,
                               uint16_t ink, uint16_t track, uint16_t background)
{
#ifdef XIAOKE_PREVIEW_ELEMENTS
    preview_element("ring", x, y, diameter, diameter, "", percent, ink);
#endif
    base_display_progress_ring(x, y, diameter, percent, ink, track, background);
}
void Board::DisplayText(int x, int y, const char *text, uint16_t color, uint8_t size)
{
#ifdef XIAOKE_PREVIEW_ELEMENTS
    preview_element("text", x, y, text_metrics::width(text) * size,
                    text_metrics::height(text) * size, text, 12 * size, color);
#endif
    base_display_text(x, y, text, color, size);
}
void Board::DisplayHeading(int x, int y, const char *text, uint16_t color,
                           uint16_t background, int size, bool app_title)
{
#ifdef XIAOKE_PREVIEW_ELEMENTS
    if (app_title && size == 12) {
        preview_element("text", x, y + 3, text_metrics::width(text), size, text, size, color);
    } else {
        int width = 0;
        for (const char *p = text; *p;)
            width += heading_font::advance(text_metrics::next(p), size);
        preview_element("text", x, y, width, heading_font::height(size), text, size, color);
    }
#endif
    base_display_heading(x, y, text, color, background, size, app_title);
}
void Board::DisplayFlush() { base_display_flush(); }
void Board::DisplayTextClipped(int x, int y, const char *text, uint16_t color,
                               int left, int right, int top, int bottom)
{
#ifdef XIAOKE_PREVIEW_ELEMENTS
    const int x0 = std::max({0, x, left});
    const int y0 = std::max({0, y, top});
    const int x1 = std::min({DisplayWidth(), x + text_metrics::width(text), right});
    const int y1 = std::min({DisplayHeight(), y + text_metrics::height(text), bottom});
    preview_element("clip-text", x0, y0, x1 - x0, y1 - y0, text, 12, color);
#endif
    base_display_text_clipped(x, y, text, color, left, right, top, bottom);
}
void Board::DisplayFlushRows(int y, int rows) { base_display_flush_rows(y, rows); }
bool Board::ButtonRead(BoardButton) { return false; }
bool Board::ButtonPressed(BoardButton) { return false; }
bool Board::ButtonLongPress(BoardButton, uint32_t) { return false; }
#ifndef HOST_TEST
bool Board::StartNetwork() { return wifi_manager_start(); }
bool Board::ConfigureNetwork() { return wifi_manager_configure(); }
bool Board::NetworkConnected() const { return wifi_manager_is_connected(); }
bool Board::SynchronizeClock() { return wifi_manager_sync_time(); }
#endif
