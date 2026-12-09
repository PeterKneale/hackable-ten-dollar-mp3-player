/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GC9106 LCD (128x160, RGB565) on the SL6801 LCD controller: panel
 * bring-up, rectangles, images, 5x7 text and the backlight PWM.
 *
 * Based on the Rockbox YP3 port (firmware/target/arm/sl6801/yp3/
 * lcd-yp3.c, backlight-yp3.c, gpio-yp3.c): register facts, pad list and the
 * panel's init byte stream. Verified on our unit (hello world, 2026-12-08).
 *
 * The controller sends either a command byte or 1-4 data bytes per
 * transfer, so every pixel goes through data(); fine for a 128x160 panel.
 */
#include <stdint.h>
#include "font5x7.h"
#include "hw.h"
#include "lcd.h"

#define CLK_ROOT_SRC8   (1u << 5)
#define CLK_SEL_27      0x400800f4u
#define CLK_SEL_3F      0x4008010cu


#define LCDC            0x40095000u
#define LCD_MODE0       (LCDC + 0x00u)
#define LCD_IF_MODE     (LCDC + 0x08u)
#define LCD_STATUS      (LCDC + 0x14u)
#define LCD_CONTROL     (LCDC + 0x20u)
#define LCD_COMMAND     (LCDC + 0x24u)
#define LCD_COUNT       (LCDC + 0x28u)
#define LCD_DATA        (LCDC + 0x30u)
#define LCD_PIN_SEL_LO  (LCDC + 0x40u)
#define LCD_PIN_SEL_HI  (LCDC + 0x44u)
#define ST_BUSY         0x60000000u
#define ST_DONE         0x80000000u
#define CTRL_KIND_MASK  0x30eu          /* command-byte count and transfer kind */
#define CTRL_COMMAND    0x7u            /* start | write | no data */
#define CTRL_DATA       0xbu            /* start | write | no command */

#define PWM3            (0x40084000u + 0x20u + 0x20u * 3u)
#define PWM_BUSY        (1u << 28)

#define COL_OFFSET 2u
#define ROW_OFFSET 1u
#define POLLS 1000000u


int lcd_err;                         /* first failing step, 0 = all fine */

/* Clock gate on; a timeout records `step` in lcd_err. */
static void lcd_gate_on(uint32_t id, int step)
{
    if (!gate_on(id) && !lcd_err)
        lcd_err = step;
}

/* Pad as a plain output/peripheral pin: direction 0, pull-up or none. */
static void pad(uint32_t bank, uint32_t pin, uint32_t mux, int high, int pull_up)
{
    pad_cfg(bank, pin, mux, high, 0, pull_up ? 2u : 0u, pull_up ? 2u : 0u);
}

static void wait_status(uint32_t mask, uint32_t want, int step)
{
    for (uint32_t i = 0; i < POLLS; ++i)
        if ((REG(LCD_STATUS) & mask) == want)
            return;
    if (!lcd_err) lcd_err = step;
}

static void cmd(uint8_t c)
{
    if (lcd_err) return;
    REG(LCD_COMMAND) = c;
    wait_status(ST_BUSY, 0, 10);
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~CTRL_KIND_MASK) | CTRL_COMMAND;
    wait_status(ST_DONE, ST_DONE, 11);
    REG(LCD_STATUS) = ST_DONE;
}

/* Up to 4 bytes, sent low byte first. */
static void data(uint32_t v, uint32_t bytes)
{
    if (lcd_err) return;
    REG(LCD_DATA) = v;
    REG(LCD_COUNT) = bytes - 1u;
    wait_status(ST_BUSY, 0, 12);
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~0xeu) | CTRL_DATA;
    wait_status(ST_DONE, ST_DONE, 13);
    REG(LCD_STATUS) = ST_DONE;
}

static void cmd_bytes(uint8_t c, const uint8_t *b, unsigned n)
{
    cmd(c);
    for (unsigned i = 0; i < n; ++i)
        data(b[i], 1);
}

static void window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    cmd(0x2a);
    data(0, 1); data(x + COL_OFFSET, 1); data(0, 1); data(x + w - 1u + COL_OFFSET, 1);
    cmd(0x2b);
    data(0, 1); data(y + ROW_OFFSET, 1); data(0, 1); data(y + h - 1u + ROW_OFFSET, 1);
    cmd(0x2c);
}

/* RGB565, high byte first on the wire. */
static uint32_t wire(uint16_t c) { return (uint32_t)(c >> 8) | (uint32_t)(c & 0xffu) << 8; }

void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    window(x, y, w, h);
    uint32_t two = wire(c) | wire(c) << 16;
    for (uint32_t n = w * h; n >= 2 && !lcd_err; n -= 2)
        data(two, 4);
    if ((w * h) & 1u)
        data(wire(c), 2);
}

void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    window(x, y, w, h);
    uint32_t n = w * h;
    for (; n >= 2 && !lcd_err; n -= 2, px += 2)
        data(wire(px[0]) | wire(px[1]) << 16, 4);
    if (n)
        data(wire(px[0]), 2);
}

void text(uint32_t x, uint32_t y, const char *s, uint32_t scale, uint16_t fg, uint16_t bg)
{
    for (; *s && !lcd_err; ++s, x += 6u * scale) {
        const uint8_t *g = font5x7[(*s < 0x20 || *s > 0x7e) ? 0 : *s - 0x20];
        window(x, y, 6u * scale, 8u * scale);
        for (uint32_t row = 0; row < 8u * scale; ++row)
            for (uint32_t col = 0; col < 6u * scale; ++col) {
                uint32_t cx = col / scale, cy = row / scale;
                int on = cx < 5u && (g[cx] >> cy) & 1u;
                data(wire(on ? fg : bg), 2);
            }
    }
}

uint32_t text_width(const char *s, uint32_t scale)
{
    uint32_t n = 0;
    while (s[n]) ++n;
    return n * 6u * scale;
}

void lcd_init(void)
{
    static const uint8_t f0[14] = {0x31,0x4c,0x24,0x58,0xa8,0x26,0x28,0x00,0x2c,0x0c,0x0c,0x15,0x15,0x0f};
    static const uint8_t f1[14] = {0x0e,0x2d,0x24,0x3e,0x99,0x12,0x13,0x00,0x0a,0x0d,0x0d,0x14,0x13,0x0f};
    static const uint8_t lcd_pads[][2] = {
        {1, 18}, {3, 1}, {3, 2}, {3, 3}, {1, 5}, {1, 4}, {1, 3}, {1, 2}, {1, 1}, {1, 0}, {3, 10},
    };

    if (REG(LCD_STATUS) & ST_BUSY) { lcd_err = 1; return; }
    pad(3, 0, MUX_ANALOG, 0, 0);        /* key ladder must be analog or the bus shows noise */
    for (unsigned i = 0; i < sizeof lcd_pads / sizeof lcd_pads[0]; ++i)
        pad(lcd_pads[i][0], lcd_pads[i][1], MUX_LCD, 0, 0);
    pad(1, 10, MUX_1, 1, 1);            /* panel reset, active low */

    lcd_gate_on(GATE_LCD, 2);
    REG(CLK_ROOT) |= CLK_ROOT_SRC8;     /* 96 MHz source 8 / 6 = 16 MHz LCD clock */
    REG(CLK_SEL_3F) |= 1u << 4;
    field(CLK_SEL_3F, 8, 0xfu, 6u - 1u);
    REG(CLK_SEL_3F) |= CLK_SEL_ENABLE;

    REG(LCD_IF_MODE) &= ~1u;
    REG(LCD_MODE0) = 0;
    REG(GPIO_PIN_ENABLE) |= 0xffd0u;
    REG(LCD_PIN_SEL_LO) = 0xabf1ffffu;
    REG(LCD_PIN_SEL_HI) = 0x58764029u;
    if (lcd_err) return;

    /* Reset pulse on GPIO1.10 (active low). */
    REG(GPIO_SET(1)) = 1u << 10; delay_ms(10);
    REG(GPIO_CLEAR(1)) = 1u << 10; delay_ms(10);
    REG(GPIO_SET(1)) = 1u << 10; delay_ms(50);

    /* The byte stream lcd-yp3.c's init produces after its reordering. */
    cmd(0xfe); cmd(0xfe); cmd(0xef);
    cmd_bytes(0xaf, (const uint8_t[]){0x80}, 1);
    cmd_bytes(0xb3, (const uint8_t[]){0x03}, 1);
    cmd_bytes(0xb6, (const uint8_t[]){0x11}, 1);
    cmd_bytes(0xac, (const uint8_t[]){0x1a}, 1);
    cmd_bytes(0xa3, (const uint8_t[]){0x11}, 1);
    cmd(0x21);                          /* inversion on shows RGB565 as itself on this panel */
    cmd_bytes(0x36, (const uint8_t[]){0xd0}, 1);
    cmd_bytes(0x3a, (const uint8_t[]){0x05}, 1);
    cmd_bytes(0xb4, (const uint8_t[]){0x21}, 1);
    cmd_bytes(0xf0, f0, 14);
    cmd_bytes(0xf1, f1, 14);
    cmd(0xfe); cmd(0xff);
    cmd_bytes(0x35, (const uint8_t[]){0x00}, 1);
    cmd_bytes(0x44, (const uint8_t[]){0x00}, 1);
    cmd(0x11);
    delay_ms(120);
    cmd(0x29);
    cmd_bytes(0x36, (const uint8_t[]){0xc0}, 1);
}

void backlight(unsigned percent)
{
    if (REG(PWM3) & PWM_BUSY) { if (!lcd_err) lcd_err = 20; return; }
    pad(1, 17, MUX_ALT5, 0, 0);
    lcd_gate_on(GATE_PWM, 21);
    REG(CLK_SEL_27) = (REG(CLK_SEL_27) & ~(1u << 4)) | CLK_SEL_ENABLE;
    REG(PWM3) = 1u << 6;
    REG(PWM3) |= 0x3fu;
    for (uint32_t i = 0; i < POLLS; ++i)
        if (!(REG(PWM3) & PWM_BUSY)) {
            REG(PWM3 + 4u) = (48000u << 16) | (percent * 480u);
            return;
        }
    if (!lcd_err) lcd_err = 22;
}
