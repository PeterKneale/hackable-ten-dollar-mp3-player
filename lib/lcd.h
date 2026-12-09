/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GC9106 LCD, 128x160 pixels, RGB565 colours (lcd.c). Coordinates are
 * pixels from the top-left corner; nothing is clipped, so keep inside
 * W x H. */
#ifndef YP3_LCD_H
#define YP3_LCD_H
#include <stdint.h>
#include "sl6801.h"

#define W 128                           /* screen width */
#define H 160                           /* screen height */

/* RGB565 from 8-bit components. */
#define RGB565(r, g, b) ((uint16_t)(((r) & 0xf8) << 8 | ((g) & 0xfc) << 3 | (b) >> 3))

/* First failing step, 0 = all fine: 1 LCD busy at start, 2 LCD clock gate never acked,
 * 10-13 LCD command/data poll timeout, 20-22 backlight PWM. Drawing stops once set. */
extern int lcd_err;

/* Pads, clocks, reset pulse and the panel's init sequence. Check lcd_err. */
void lcd_init(void);
void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c);
/* w*h RGB565 pixels, row by row. */
void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px);
/* Printable ASCII in the 5x7 font on a 6x8 cell, magnified by `scale`. */
void text(uint32_t x, uint32_t y, const char *s, uint32_t scale, uint16_t fg, uint16_t bg);
uint32_t text_width(const char *s, uint32_t scale);
/* Backlight PWM duty, 0-100. */
void backlight(unsigned percent);

#endif
