/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Shared screen pieces (ui.c): the colour scheme, text helpers, the header
 * bar with its clock and battery, and full-screen messages. */
#ifndef YP3_UI_H
#define YP3_UI_H
#include <stdint.h>
#include "config.h"
#include "lcd.h"

/* Colours: all but UI_ERR come from player.cfg (config.c has the defaults). */
#define BG     cfg.background
#define FG     cfg.text
#define DIM    cfg.dim
#define HI     cfg.accent
#define SEL_BG cfg.highlight
#define BAR    cfg.bar
#define HEAD   cfg.header
#define UI_ERR RGB565(255, 0, 0)

/* Font metrics at scale 1 (lib/font5x7.h in a 6x8 cell). */
#define CHAR_W     6u
#define LINE_CHARS 21u              /* whole characters across the panel */
#define LINE_H     10u              /* text row pitch */

/* Header bar: a title on the left, clock and battery from STATUS_X. */
#define HEADER_H 12u
#define STATUS_X 70u

/* Text cut to max characters (at most 23) and padded with spaces to max. */
void text_fit(uint32_t x, uint32_t y, const char *s, unsigned max, uint16_t fg, uint16_t bg);

/* One text row on BG, centred; longer than the panel: cut to fit. */
void line_centred(uint32_t y, const char *s, uint16_t fg);

/* A centred line at scale 2 if big and it fits, else scale 1 (cut to fit).
 * Returns the y for the next line. */
uint32_t centred(uint32_t y, const char *s, int big, uint16_t fg, uint16_t bg);

/* Clear the screen to BG, then an error title, a detail line and a code. */
void message(const char *title, const char *detail, uint32_t code);

/* The start-up screen from player.cfg: title, name, greeting, and the
 * number of a bad line in red (cfg_rc from config_load()). */
void splash_draw(int cfg_rc);

/* Clear the screen and draw the header bar with title (in HI). */
void header(const char *title);

/* The clock and battery at the right of the header. status_poll() reads the
 * battery every 30 s and redraws only on a change; force does both now. */
void status_draw(void);
void status_poll(int force);
#endif
