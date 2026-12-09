/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The five keys, three different kinds of input:
 *
 *   Up/Down      a resistor ladder on pad 3.0, read by ADC channel 1.
 *                Idle reads ~0xE93; Down pulls it below 0x5C0, Up below 0xC90.
 *   Left/Right   one pad, 3.12, shared by both keys. With a pull-down the
 *                pad reads high only if Left is pressed; with a pull-up it
 *                reads low only if Right is pressed.
 *   Centre       the power key, wired to the PMU: register 0x2A bit 1.
 *
 * Based on the Rockbox YP3 port (button-yp3.c, adc-yp3.c), which found the
 * pads, thresholds and ADC set-up. Verified on our unit with ./yp3 keys
 * (2026-12-08). The PMU is only read here, never written.
 */
#include "hw.h"
#include "keys.h"

#define ADC_BASE        0x40096000u
#define ADC_CTRL        (ADC_BASE + 0x00u)
#define ADC_RUN         (ADC_BASE + 0x04u)
#define ADC_REG_0C      (ADC_BASE + 0x0cu)      /* roles unknown: Rockbox clears them */
#define ADC_MODE0       (ADC_BASE + 0x10u)
#define ADC_MODE1       (ADC_BASE + 0x18u)
#define ADC_CH_CONFIG(ch) (ADC_BASE + 0x20u + (ch) * 0x10u)
#define ADC_CH_SAMPLE(ch) (ADC_BASE + 0x24u + (ch) * 0x10u)
#define ADC_CTRL_INIT   0x80180000u
#define ADC_RUN_VALUE   0xa800u
#define ADC_KEY_CH      1u
#define ADC_KEY_CONFIG  0x0fff0030u

#define LADDER_BANK     3u
#define LADDER_PIN      0u
#define LR_BANK         3u
#define LR_PIN          12u
#define LADDER_DOWN_BELOW 0x5c0u
#define LADDER_UP_BELOW   0xc90u

static int adc_ok;

int keys_init(void)
{
    if (REG(ADC_RUN) == ADC_RUN_VALUE && (REG(ADC_CTRL) & (1u << ADC_KEY_CH)))
        return adc_ok = 1, 0;
    if (!gate_on(GATE_ADC))
        return adc_ok = 0, -1;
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
    pad_cfg(LADDER_BANK, LADDER_PIN, MUX_ANALOG, 0, 0, 0, 0);
    delay_us(2000);                     /* let a first conversion land */
    adc_ok = 1;
    return 1;
}

void keys_sample(struct key_sample *s)
{
    uint32_t bit = 1u << LR_PIN;
    s->adc = adc_ok ? REG(ADC_CH_SAMPLE(ADC_KEY_CH)) & 0xfffu : 0xffffffffu;
    pad_cfg(LR_BANK, LR_PIN, MUX_GPIO, 0, 0, 1, 3);     /* pull-down */
    delay_us(1000);
    s->lr_pulldown = (REG(GPIO_INPUT(LR_BANK)) & bit) != 0;
    pad_cfg(LR_BANK, LR_PIN, MUX_GPIO, 0, 0, 2, 2);     /* pull-up: left like this */
    delay_us(1000);
    s->lr_pullup = (REG(GPIO_INPUT(LR_BANK)) & bit) != 0;
    s->pmu2a = 0;
    s->pmu_err = (int8_t)pmu_read(PMU_REG_POWER_STATUS, &s->pmu2a);
}

uint32_t keys_decode(const struct key_sample *s)
{
    uint32_t keys = 0;
    if (s->adc < LADDER_DOWN_BELOW)
        keys |= K_DOWN;
    else if (s->adc < LADDER_UP_BELOW)
        keys |= K_UP;
    if (!s->lr_pullup)
        keys |= K_RIGHT;
    else if (s->lr_pulldown)
        keys |= K_LEFT;
    if (!s->pmu_err && (s->pmu2a & PMU2A_KEY_DOWN))
        keys |= K_CENTRE;
    return keys;
}

uint32_t keys_read(void)
{
    struct key_sample s;
    keys_sample(&s);
    return keys_decode(&s);
}
