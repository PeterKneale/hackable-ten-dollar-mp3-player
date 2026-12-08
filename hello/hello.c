/* YP3 hello world: GC9106 LCD bring-up and text, run from SRAM by the boot ROM.
 * Register facts and the panel init order are from the Rockbox YP3 port
 * (firmware/target/arm/sl6801/yp3/lcd-yp3.c, backlight-yp3.c, gpio-yp3.c). */
#include <stdint.h>
#include "font5x7.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))

#define COUNTER_LO      0x40082104u     /* 1 MHz free-running */

#define CLK_ROOT        0x40080030u
#define CLK_ROOT_SRC8   (1u << 5)
#define CLK_GATE_ACK(id) (0x40080060u + 4u * ((id) / 32u))
#define CLK_GATE_REQ(id) (0x40080070u + 4u * ((id) / 32u))
#define GATE_PWM        0x44u
#define GATE_LCD        0x5cu
#define CLK_SEL_27      0x400800f4u
#define CLK_SEL_3F      0x4008010cu
#define CLK_SEL_ENABLE  (1u << 0)

#define GPIO_BANK(b)    (0x40081000u + 0x40u * (b))
#define GPIO_PIN_ENABLE 0x40081404u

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

#define W 128
#define H 160
#define COL_OFFSET 2u
#define ROW_OFFSET 1u
#define POLLS 1000000u

enum { MUX_GPIO = 0, MUX_1 = 1, MUX_ALT5 = 5, MUX_LCD = 0xc, MUX_ANALOG = 0xf };

static int err;                         /* first failing step, 0 = all fine */

static void delay_ms(uint32_t ms)
{
    uint32_t t0 = REG(COUNTER_LO);
    for (uint32_t i = 0; i < 50u * POLLS && REG(COUNTER_LO) - t0 < ms * 1000u; ++i)
        ;
}

static void gate_on(uint32_t id, int step)
{
    uint32_t bit = 1u << (id % 32u);
    REG(CLK_GATE_REQ(id)) |= bit;
    REG(CLK_GATE_ACK(id)) |= bit;
    __asm volatile("dsb" ::: "memory");
    for (uint32_t i = 0; i < POLLS; ++i)
        if (REG(CLK_GATE_ACK(id)) & bit)
            return;
    if (!err) err = step;
}

static void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v)
{
    REG(addr) = (REG(addr) & ~(mask << shift)) | ((v & mask) << shift);
}

/* pull_up selects the (A=2, B=2) pull fields; otherwise no pull. */
static void pad(uint32_t bank, uint32_t pin, uint32_t mux, int high, int pull_up)
{
    uint32_t base = GPIO_BANK(bank), sh = (pin & 15u) * 2u;
    field(base + (pin >> 3) * 4u, (pin & 7u) * 4u, 0xfu, mux);
    REG(base + (high ? 0x34u : 0x38u)) = 1u << pin;
    field(base + 0x14u + (pin >> 4) * 4u, sh, 3u, 0);
    field(base + 0x24u + (pin >> 4) * 4u, sh, 3u, pull_up ? 2u : 0u);
    field(base + 0x2cu + (pin >> 4) * 4u, sh, 3u, pull_up ? 2u : 0u);
}

static void wait_status(uint32_t mask, uint32_t want, int step)
{
    for (uint32_t i = 0; i < POLLS; ++i)
        if ((REG(LCD_STATUS) & mask) == want)
            return;
    if (!err) err = step;
}

static void cmd(uint8_t c)
{
    if (err) return;
    REG(LCD_COMMAND) = c;
    wait_status(ST_BUSY, 0, 10);
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~CTRL_KIND_MASK) | CTRL_COMMAND;
    wait_status(ST_DONE, ST_DONE, 11);
    REG(LCD_STATUS) = ST_DONE;
}

/* Up to 4 bytes, sent low byte first. */
static void data(uint32_t v, uint32_t bytes)
{
    if (err) return;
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

static void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    window(x, y, w, h);
    uint32_t two = wire(c) | wire(c) << 16;
    for (uint32_t n = w * h; n >= 2 && !err; n -= 2)
        data(two, 4);
    if ((w * h) & 1u)
        data(wire(c), 2);
}

static void text(uint32_t x, uint32_t y, const char *s, uint32_t scale, uint16_t fg, uint16_t bg)
{
    for (; *s && !err; ++s, x += 6u * scale) {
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

static uint32_t text_width(const char *s, uint32_t scale)
{
    uint32_t n = 0;
    while (s[n]) ++n;
    return n * 6u * scale;
}

static void lcd_init(void)
{
    static const uint8_t f0[14] = {0x31,0x4c,0x24,0x58,0xa8,0x26,0x28,0x00,0x2c,0x0c,0x0c,0x15,0x15,0x0f};
    static const uint8_t f1[14] = {0x0e,0x2d,0x24,0x3e,0x99,0x12,0x13,0x00,0x0a,0x0d,0x0d,0x14,0x13,0x0f};
    static const uint8_t lcd_pads[][2] = {
        {1, 18}, {3, 1}, {3, 2}, {3, 3}, {1, 5}, {1, 4}, {1, 3}, {1, 2}, {1, 1}, {1, 0}, {3, 10},
    };

    if (REG(LCD_STATUS) & ST_BUSY) { err = 1; return; }
    pad(3, 0, MUX_ANALOG, 0, 0);        /* key ladder must be analog or the bus shows noise */
    for (unsigned i = 0; i < sizeof lcd_pads / sizeof lcd_pads[0]; ++i)
        pad(lcd_pads[i][0], lcd_pads[i][1], MUX_LCD, 0, 0);
    pad(1, 10, MUX_1, 1, 1);            /* panel reset, active low */

    gate_on(GATE_LCD, 2);
    REG(CLK_ROOT) |= CLK_ROOT_SRC8;     /* 96 MHz source 8 / 6 = 16 MHz LCD clock */
    REG(CLK_SEL_3F) |= 1u << 4;
    field(CLK_SEL_3F, 8, 0xfu, 6u - 1u);
    REG(CLK_SEL_3F) |= CLK_SEL_ENABLE;

    REG(LCD_IF_MODE) &= ~1u;
    REG(LCD_MODE0) = 0;
    REG(GPIO_PIN_ENABLE) |= 0xffd0u;
    REG(LCD_PIN_SEL_LO) = 0xabf1ffffu;
    REG(LCD_PIN_SEL_HI) = 0x58764029u;
    if (err) return;

    REG(GPIO_BANK(1) + 0x34u) = 1u << 10; delay_ms(10);
    REG(GPIO_BANK(1) + 0x38u) = 1u << 10; delay_ms(10);
    REG(GPIO_BANK(1) + 0x34u) = 1u << 10; delay_ms(50);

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

static void backlight(unsigned percent)
{
    if (REG(PWM3) & PWM_BUSY) { if (!err) err = 20; return; }
    pad(1, 17, MUX_ALT5, 0, 0);
    gate_on(GATE_PWM, 21);
    REG(CLK_SEL_27) = (REG(CLK_SEL_27) & ~(1u << 4)) | CLK_SEL_ENABLE;
    REG(PWM3) = 1u << 6;
    REG(PWM3) |= 0x3fu;
    for (uint32_t i = 0; i < POLLS; ++i)
        if (!(REG(PWM3) & PWM_BUSY)) {
            REG(PWM3 + 4u) = (48000u << 16) | (percent * 480u);
            return;
        }
    if (!err) err = 22;
}

static void reply(uint32_t desc, uint32_t clk_root_before, uint32_t ms)
{
    static const char msg[] = "Hello, world!";
    volatile uint8_t *r = (volatile uint8_t *)(uintptr_t)(desc + 8u);
    for (unsigned i = 0; i < 64; ++i)
        r[i] = i < sizeof msg ? (uint8_t)msg[i] : 0;
    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u + 32u);
    w[0] = (uint32_t)err;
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
