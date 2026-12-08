/* Keys, as keys/keys.c (validated on hardware): Up/Down on the ADC ladder,
 * Left/Right on pad 3.12 probed with pull-down then pull-up, Centre in PMU
 * register 0x2A bit 1 (read only). */
#include "hw.h"
#include "keys.h"

#define GATE_ADC        0x54u
#define ADC_BASE        0x40096000u
#define ADC_CTRL        (ADC_BASE + 0x00u)
#define ADC_RUN         (ADC_BASE + 0x04u)
#define ADC_CH_CONFIG(ch) (ADC_BASE + 0x20u + (ch) * 0x10u)
#define ADC_KEY_SAMPLE  (ADC_BASE + 0x24u + 0x10u)
#define GPIO3_INPUT     (0x40081000u + 0xc0u + 0x10u)

int keys_init(void)
{
    if (REG(ADC_RUN) == 0xa800u && (REG(ADC_CTRL) & 2u))
        return 0;
    if (!gate_on(GATE_ADC))
        return -1;
    delay_us(50);
    REG(ADC_CTRL) = 0x80180000u;
    REG(ADC_RUN) = 0;
    REG(ADC_BASE + 0x0cu) = 0;
    REG(ADC_BASE + 0x10u) = 0;
    REG(ADC_BASE + 0x18u) = 0;
    REG(ADC_CTRL) |= 2u;
    for (uint32_t ch = 0; ch < 10u; ++ch)
        REG(ADC_CH_CONFIG(ch)) = ch == 1u ? 0x0fff0030u : 0;
    delay_us(5000);
    REG(ADC_RUN) = 0xa800u;
    pad_cfg(3, 0, 0xfu, 0, 0, 0, 0);
    delay_us(2000);
    return 0;
}

uint32_t keys_read(void)
{
    uint32_t keys = 0, adc = REG(ADC_KEY_SAMPLE) & 0xfffu, pmu2a = 0;
    if (adc < 0x5c0u)
        keys |= K_DOWN;
    else if (adc < 0xc90u)
        keys |= K_UP;
    pad_cfg(3, 12, 0, 0, 0, 1, 3);          /* pull-down: Left reads high */
    delay_us(1000);
    int left = (REG(GPIO3_INPUT) >> 12) & 1u;
    pad_cfg(3, 12, 0, 0, 0, 2, 2);          /* pull-up: Right reads low */
    delay_us(1000);
    int right = !((REG(GPIO3_INPUT) >> 12) & 1u);
    if (right)
        keys |= K_RIGHT;
    else if (left)
        keys |= K_LEFT;
    if (!pmu_read(0x2a, &pmu2a) && (pmu2a & 0x02u))
        keys |= K_CENTRE;
    return keys;
}
