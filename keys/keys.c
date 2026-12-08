/* Button input test, run from SRAM by the boot ROM (./yp3 keys).
 *
 * Each call samples all five keys once and returns the raw readings, so the
 * host can poll it and print changes. Read-only apart from the ADC setup and
 * the Left/Right pad's pull, both as the Rockbox YP3 port does them
 * (ref/rockbox/firmware/target/arm/sl6801/yp3/button-yp3.c, adc-yp3.c):
 *
 *   Up/Down      ADC channel 1 ladder on pad GPIO3.0 (idle reads high)
 *   Left/Right   pad GPIO3.12: low with pull-up = Right, high with pull-down = Left
 *   Centre       PMU register 0x2A bit 1 (key level), read through the PMU bridge
 *
 * The PMU is only read here, never written.
 *
 * It also draws a D-pad on the LCD with the pressed keys lit. The panel is set
 * up on the first call only (STATE_MAGIC, which the host clears on load), then
 * redrawn only when the keys change.
 */
#include <stdint.h>
#include "../hello/lcd.h"

/* Kept between calls: above the payload, below the 1 KiB stack at the top. */
#define STATE           0x807b00u
#define STATE_MAGIC     0x4b455953u     /* "KEYS" */
#define CLK_GATE_ACK(id) (0x40080060u + 4u * ((id) / 32u))
#define CLK_GATE_REQ(id) (0x40080070u + 4u * ((id) / 32u))
#define GATE_ADC        0x54u
#define GPIO_BANK(b)    (0x40081000u + 0x40u * (b))

#define ADC_BASE        0x40096000u
#define ADC_CTRL        (ADC_BASE + 0x00u)
#define ADC_RUN         (ADC_BASE + 0x04u)
#define ADC_REG_0C      (ADC_BASE + 0x0cu)
#define ADC_MODE0       (ADC_BASE + 0x10u)
#define ADC_MODE1       (ADC_BASE + 0x18u)
#define ADC_CH_CONFIG(ch) (ADC_BASE + 0x20u + (ch) * 0x10u)
#define ADC_CH_SAMPLE(ch) (ADC_BASE + 0x24u + (ch) * 0x10u)
#define ADC_CTRL_INIT   0x80180000u
#define ADC_RUN_VALUE   0xa800u
#define ADC_KEY_CH      1u
#define ADC_KEY_CONFIG  0x0fff0030u

#define PMU_CMD         0x40085104u
#define PMU_IN          0x4008510cu
#define PMU_STATUS      0x40085110u
#define PMU_START       0x80000000u
#define PMU_POWER_STATUS 0x2au

#define KEY_LR_BANK     3u
#define KEY_LR_PIN      12u
#define KEY_LADDER_PIN  0u
#define MUX_GPIO        0x0u
#define MUX_ANALOG      0xfu

/* Rockbox's ladder thresholds (12-bit sample) */
#define LADDER_DOWN_BELOW 0x5c0u
#define LADDER_UP_BELOW   0xc90u

#define K_UP     0x01u
#define K_DOWN   0x02u
#define K_LEFT   0x04u
#define K_RIGHT  0x08u
#define K_CENTRE 0x10u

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

static void delay_us(uint32_t us)
{
    uint32_t t0 = REG(COUNTER_LO);
    for (uint32_t i = 0; i < 10000000u && REG(COUNTER_LO) - t0 < us; ++i)
        ;
}

static void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v)
{
    REG(addr) = (REG(addr) & ~(mask << shift)) | ((v & mask) << shift);
}

/* Pad mux, dir 0 and the pull fields (A, B) as gpio-yp3.c's pull codes:
 * none (0, 0), up (2, 2), down (1, 3). */
static void pad(uint32_t bank, uint32_t pin, uint32_t mux, uint32_t a, uint32_t b)
{
    uint32_t base = GPIO_BANK(bank), sh = (pin & 15u) * 2u;
    field(base + (pin >> 3) * 4u, (pin & 7u) * 4u, 0xfu, mux);
    field(base + 0x14u + (pin >> 4) * 4u, sh, 3u, 0);
    field(base + 0x24u + (pin >> 4) * 4u, sh, 3u, a);
    field(base + 0x2cu + (pin >> 4) * 4u, sh, 3u, b);
}

static int gate_on(uint32_t id)
{
    uint32_t bit = 1u << (id % 32u);
    if ((REG(CLK_GATE_REQ(id)) & bit) && (REG(CLK_GATE_ACK(id)) & bit))
        return 1;
    REG(CLK_GATE_REQ(id)) |= bit;
    REG(CLK_GATE_ACK(id)) |= bit;
    __asm volatile("dsb" ::: "memory");
    for (uint32_t i = 0; i < 1000000u; ++i)
        if (REG(CLK_GATE_ACK(id)) & bit)
            return 1;
    return 0;
}

/* adc-yp3.c's controller start, channel 1 only. Skipped when it already
 * runs (a previous call), so polling does not restart conversions.
 * Returns 0 = was running, 1 = started now, -1 = clock gate never acked. */
static int adc_start(void)
{
    if (REG(ADC_RUN) == ADC_RUN_VALUE && (REG(ADC_CTRL) & (1u << ADC_KEY_CH)))
        return 0;
    if (!gate_on(GATE_ADC))
        return -1;
    delay_us(50);
    REG(ADC_CTRL) = ADC_CTRL_INIT;
    REG(ADC_RUN) = 0;
    REG(ADC_REG_0C) = 0;
    REG(ADC_MODE0) = 0;
    REG(ADC_MODE1) = 0;
    REG(ADC_CTRL) |= 1u << ADC_KEY_CH;
    for (uint32_t ch = 0; ch < 10u; ++ch)
        REG(ADC_CH_CONFIG(ch)) = ch == ADC_KEY_CH ? ADC_KEY_CONFIG : 0;
    delay_us(5000);
    REG(ADC_RUN) = ADC_RUN_VALUE;
    pad(KEY_LR_BANK, KEY_LADDER_PIN, MUX_ANALOG, 0, 0);
    delay_us(2000);                     /* let a first conversion land */
    return 1;
}

/* svc.c's PMU bridge read (no write path). 0 = ok, else the failing step. */
static int pmu_read(uint32_t index, uint32_t *value)
{
    uint32_t cmd = (index << 8) | 0x40000061u;
    if ((REG(PMU_CMD) & PMU_START) || (REG(PMU_STATUS) & 0xf000u))
        return 1;
    REG(PMU_CMD) = cmd;
    if (REG(PMU_CMD) != cmd)
        return 2;
    REG(PMU_CMD) = cmd | PMU_START;
    for (unsigned poll = 0; poll < 64u; ++poll) {
        delay_us(500);
        uint32_t v = REG(PMU_CMD);
        if (v & PMU_START)
            continue;
        if (v != cmd)
            return 3;
        *value = REG(PMU_IN) & 0xffu;
        return (REG(PMU_STATUS) & 0xf000u) ? 4 : 0;
    }
    return 5;
}

void keys_main(uint32_t desc)
{
    uint32_t t0 = REG(COUNTER_LO);
    uint32_t keys = 0, pmu2a = 0xffffffffu;
    int adc_state = adc_start();
    uint32_t adc = adc_state < 0 ? 0xffffffffu : REG(ADC_CH_SAMPLE(ADC_KEY_CH)) & 0xfffu;

    /* Left/Right: Right pulls the pad low, Left pulls it high. Leave it
     * with the pull-up, as Rockbox's scan does between probes. */
    uint32_t in = GPIO_BANK(KEY_LR_BANK) + 0x10u, bit = 1u << KEY_LR_PIN;
    pad(KEY_LR_BANK, KEY_LR_PIN, MUX_GPIO, 1, 3);       /* pull-down */
    delay_us(1000);
    uint32_t lr_pulldown = (REG(in) & bit) ? 1u : 0u;
    pad(KEY_LR_BANK, KEY_LR_PIN, MUX_GPIO, 2, 2);       /* pull-up */
    delay_us(1000);
    uint32_t lr_pullup = (REG(in) & bit) ? 1u : 0u;

    int pmu_err = pmu_read(PMU_POWER_STATUS, &pmu2a);

    if (adc_state >= 0 && adc < LADDER_DOWN_BELOW)
        keys |= K_DOWN;
    else if (adc_state >= 0 && adc < LADDER_UP_BELOW)
        keys |= K_UP;
    if (!lr_pullup)
        keys |= K_RIGHT;
    else if (lr_pulldown)
        keys |= K_LEFT;
    if (!pmu_err && (pmu2a & 0x02u))
        keys |= K_CENTRE;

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
    w[1] = adc;
    w[2] = lr_pullup | lr_pulldown << 1;
    w[3] = pmu2a;
    w[4] = (uint32_t)pmu_err;
    w[5] = (uint32_t)adc_state;
    w[6] = REG(COUNTER_LO) - t0;        /* microseconds taken */
    w[7] = (uint32_t)lcd_err;
}
