/* hello/lcd.c: GC9106 panel on the YP3, 128x160 RGB565. */
#ifndef YP3_LCD_H
#define YP3_LCD_H
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define COUNTER_LO      0x40082104u     /* 1 MHz free-running */
#define CLK_ROOT        0x40080030u
#define W 128
#define H 160

/* First failing step, 0 = all fine: 1 LCD busy at start, 2 LCD clock gate never acked,
 * 10-13 LCD command/data poll timeout, 20-22 backlight PWM. Drawing stops once set. */
extern int lcd_err;

void delay_ms(uint32_t ms);
void lcd_init(void);
void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c);
void text(uint32_t x, uint32_t y, const char *s, uint32_t scale, uint16_t fg, uint16_t bg);
uint32_t text_width(const char *s, uint32_t scale);
void backlight(unsigned percent);

#endif
