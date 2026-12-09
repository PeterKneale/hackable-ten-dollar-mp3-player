/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3 hello world, run from SRAM by the boot ROM or booted from flash.
 * The LCD code is in lcd.c. */
#include <stdint.h>
#include "lcd.h"

static void reply(uint32_t desc, uint32_t clk_root_before, uint32_t ms)
{
    static const char msg[] = "Hello, world!";
    volatile uint8_t *r = (volatile uint8_t *)(uintptr_t)(desc + 8u);
    for (unsigned i = 0; i < 64; ++i)
        r[i] = i < sizeof msg ? (uint8_t)msg[i] : 0;
    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u + 32u);
    w[0] = (uint32_t)lcd_err;
    w[1] = clk_root_before;
    w[2] = ms;
}

void hello_main(uint32_t desc)
{
    uint32_t t0 = REG(COUNTER_LO), clk_root = REG(CLK_ROOT);
    const uint16_t navy = 0x0010, white = 0xffff, yellow = 0xffe0, cyan = 0x07ff;

    lcd_init();
    fill(0, 0, W, H, navy);
    text((W - text_width("Hello,", 3)) / 2, 40, "Hello,", 3, white, navy);
    text((W - text_width("world!", 3)) / 2, 72, "world!", 3, yellow, navy);
    text((W - text_width("from the YP3", 1)) / 2, 120, "from the YP3", 1, cyan, navy);
    backlight(60);
    if (desc)                           /* 0 when booted from flash */
        reply(desc, clk_root, (REG(COUNTER_LO) - t0) / 1000u);
}
