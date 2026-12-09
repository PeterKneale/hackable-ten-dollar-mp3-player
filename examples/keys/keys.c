/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Button input test, run from SRAM by the boot ROM (./yp3 keys).
 *
 * Each call samples all five keys once (lib/keys.c explains the wiring) and
 * returns the raw readings, so the host can poll it and print changes.
 *
 * It also draws a D-pad on the LCD with the pressed keys lit. The panel is set
 * up on the first call only (STATE_MAGIC, which the host clears on load), then
 * redrawn only when the keys change.
 */
#include <stdint.h>
#include "hw.h"
#include "keys.h"
#include "lcd.h"

/* Kept between calls: above the payload, below the 1 KiB stack at the top. */
#define STATE           0x807b00u
#define STATE_MAGIC     0x4b455953u     /* "KEYS" */

/* D-pad layout: boxes around the centre key, labels inside. */
#define BOX 30u
#define BOX_GAP 4u
#define PAD_X ((W - BOX) / 2u)
#define PAD_Y 76u
static const struct { uint32_t key, x, y; const char *label; } boxes[] = {
    {K_UP,     PAD_X,                   PAD_Y - BOX - BOX_GAP, "U"},
    {K_DOWN,   PAD_X,                   PAD_Y + BOX + BOX_GAP, "D"},
    {K_LEFT,   PAD_X - BOX - BOX_GAP,   PAD_Y,                 "L"},
    {K_RIGHT,  PAD_X + BOX + BOX_GAP,   PAD_Y,                 "R"},
    {K_CENTRE, PAD_X,                   PAD_Y,                 "OK"},
};
static const uint16_t navy = 0x0010, grey = 0x4208, yellow = 0xffe0, white = 0xffff, black = 0;

static void draw_keys(uint32_t keys)
{
    for (unsigned i = 0; i < sizeof boxes / sizeof boxes[0]; ++i) {
        int on = (keys & boxes[i].key) != 0;
        uint16_t bg = on ? yellow : grey, fg = on ? black : white;
        fill(boxes[i].x, boxes[i].y, BOX, BOX, bg);
        uint32_t tw = text_width(boxes[i].label, 2);
        text(boxes[i].x + (BOX - tw) / 2u, boxes[i].y + (BOX - 16u) / 2u, boxes[i].label, 2, fg, bg);
    }
}

static void draw_screen(void)
{
    fill(0, 0, W, H, navy);
    text((W - text_width("Keys", 2)) / 2u, 6, "Keys", 2, white, navy);
    text((W - text_width("press any key", 1)) / 2u, 148, "press any key", 1, white, navy);
    draw_keys(0);
    backlight(60);
}

void keys_main(uint32_t desc)
{
    uint32_t t0 = REG(COUNTER_LO);
    struct key_sample ks;
    int adc_state = keys_init();
    keys_sample(&ks);
    uint32_t keys = keys_decode(&ks);

    volatile uint32_t *state = (volatile uint32_t *)(uintptr_t)STATE;
    if (state[0] != STATE_MAGIC) {
        lcd_init();
        draw_screen();
        state[1] = 0;
        if (!lcd_err)
            state[0] = STATE_MAGIC;
    }
    if (!lcd_err && keys != state[1]) {
        draw_keys(keys);
        state[1] = keys;
    }

    volatile uint8_t *r = (volatile uint8_t *)(uintptr_t)(desc + 8u);
    for (unsigned i = 0; i < 64; ++i)
        r[i] = 0;
    r[0] = 'k'; r[1] = 'e'; r[2] = 'y'; r[3] = 's';
    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u + 32u);
    w[0] = keys;
    w[1] = ks.adc;
    w[2] = ks.lr_pullup | (uint32_t)ks.lr_pulldown << 1;
    w[3] = ks.pmu2a;
    w[4] = (uint32_t)ks.pmu_err;
    w[5] = (uint32_t)adc_state;
    w[6] = REG(COUNTER_LO) - t0;        /* microseconds taken */
    w[7] = (uint32_t)lcd_err;
}
