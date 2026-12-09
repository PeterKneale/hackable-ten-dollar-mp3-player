/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "fmt.h"
#include "hw.h"
#include "power.h"
#include "ui.h"

void text_fit(uint32_t x, uint32_t y, const char *s, unsigned max, uint16_t fg, uint16_t bg)
{
    char line[24];
    unsigned i = 0;
    if (max > 23)
        max = 23;
    for (; i < max && s[i]; ++i)
        line[i] = s[i];
    for (; i < max; ++i)
        line[i] = ' ';
    line[max] = 0;
    text(x, y, line, 1, fg, bg);
}

void line_centred(uint32_t y, const char *s, uint16_t fg)
{
    fill(0, y - 1, W, LINE_H, BG);
    if (strlen(s) <= LINE_CHARS)
        text((W - text_width(s, 1)) / 2, y, s, 1, fg, BG);
    else
        text_fit(1, y, s, LINE_CHARS, fg, BG);
}

uint32_t centred(uint32_t y, const char *s, int big, uint16_t fg, uint16_t bg)
{
    uint32_t sc = big && text_width(s, 2) <= W - 4 ? 2 : 1;
    if (sc == 1 && text_width(s, 1) > W - 4) {
        text_fit(2, y, s, LINE_CHARS, fg, bg);
        return y + LINE_H;
    }
    text((W - text_width(s, sc)) / 2, y, s, sc, fg, bg);
    return y + 8 * sc + 4;
}

void message(const char *title, const char *detail, uint32_t code)
{
    char hex[9];
    fill(0, 0, W, H, BG);
    text(4, 40, title, 1, UI_ERR, BG);
    text_fit(4, 56, detail, 20, FG, BG);
    put_hex(hex, code);
    text(4, 72, hex, 1, FG, BG);
}

void splash_draw(int cfg_rc)
{
    fill(0, 0, W, H, cfg.splash_bg);
    uint32_t y = 56;
    if (cfg.title[0])
        y = centred(y, cfg.title, !cfg.name[0], cfg.splash_text, cfg.splash_bg) + 4;
    if (cfg.name[0])
        y = centred(y, cfg.name, 1, cfg.splash_name, cfg.splash_bg) + 4;
    if (cfg.greeting[0])
        centred(y, cfg.greeting, 0, cfg.splash_text, cfg.splash_bg);
    if (cfg_rc < 0) {               /* bad line: say which */
        char m[24] = "player.cfg line ";
        put_uint(m + strlen(m), (uint32_t)-cfg_rc);
        centred(H - 14, m, 0, UI_ERR, cfg.splash_bg);
    }
}

void header(const char *title)
{
    fill(0, 0, W, H, BG);
    fill(0, 0, W, HEADER_H, HEAD);
    text_fit(2, 2, title, (STATUS_X - 4) / CHAR_W, HI, HEAD);
    status_draw();
}

/* ---- clock and battery ------------------------------------------------ */
#define BATTERY_EVERY_US 30000000u  /* a reading takes ~22 ms */
#define CLOCK_VALID_YEAR 2025u      /* a clock never set reads 2000 */
#define BATT_X (W - 18u)            /* 14x8 body, 2x4 nub */
#define BATT_Y 2u

static int batt_mv, batt_power = -1;
static uint32_t batt_next;
static int shown_min = -1, shown_pct = -1, shown_power = -1;

static int minute_of_day(const struct clock_time *t)
{
    return t->year >= CLOCK_VALID_YEAR ? t->hour * 60 + t->min : -2;
}

void status_draw(void)
{
    struct clock_time t;
    char c[8] = "--:--", *p = c;
    clock_read(&t);
    if (t.year >= CLOCK_VALID_YEAR) {
        unsigned h = t.hour;
        if (!cfg.clock_24h)
            h = h % 12u ? h % 12u : 12u;
        if (h >= 10 || cfg.clock_24h)
            *p++ = (char)('0' + h / 10u);
        *p++ = (char)('0' + h % 10u);
        *p++ = ':';
        *p++ = (char)('0' + t.min / 10u);
        *p++ = (char)('0' + t.min % 10u);
        *p = 0;
    }
    shown_min = minute_of_day(&t);
    int pct = batt_mv ? battery_percent(batt_mv, batt_power) : -1;
    shown_pct = pct;
    shown_power = batt_power;

    fill(STATUS_X, 0, W - STATUS_X, HEADER_H, HEAD);
    text(BATT_X - 9 - text_width(c, 1), 2, c, 1, FG, HEAD);
    if (batt_power > 0)
        text(BATT_X - 7, 2, "+", 1, BAR, HEAD);
    fill(BATT_X, BATT_Y, 14, 1, FG);
    fill(BATT_X, BATT_Y + 7, 14, 1, FG);
    fill(BATT_X, BATT_Y, 1, 8, FG);
    fill(BATT_X + 13, BATT_Y, 1, 8, FG);
    fill(BATT_X + 14, BATT_Y + 2, 2, 4, FG);
    if (pct >= 0) {
        uint32_t w = (uint32_t)(pct * 12 + 50) / 100;
        uint16_t col = pct > 30 ? BAR : pct > 10 ? HI : UI_ERR;
        if (w)
            fill(BATT_X + 1, BATT_Y + 1, w, 6, col);
    }
}

void status_poll(int force)
{
    uint32_t t = now_us();
    if (force || (int32_t)(t - batt_next) >= 0) {
        batt_next = t + BATTERY_EVERY_US;
        int mv = battery_mv();
        int pw = external_power();
        if (mv) /* smooth: playback load makes single readings jumpy */
            batt_mv = batt_mv && pw == batt_power ? (batt_mv * 3 + mv) / 4 : mv;
        batt_power = pw;
    }
    struct clock_time c;
    clock_read(&c);
    int pct = batt_mv ? battery_percent(batt_mv, batt_power) : -1;
    if (force || minute_of_day(&c) != shown_min || pct != shown_pct || batt_power != shown_power)
        status_draw();
}
