/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The five keys (keys.c). */
#ifndef YP3_KEYS_H
#define YP3_KEYS_H
#include <stdint.h>

#define K_UP     0x01u
#define K_DOWN   0x02u
#define K_LEFT   0x04u
#define K_RIGHT  0x08u
#define K_CENTRE 0x10u

/* One raw reading of every key input, for tests and debugging. */
struct key_sample {
    uint32_t adc;           /* 12-bit ladder sample (Up/Down); 0xffffffff if no ADC */
    uint8_t lr_pulldown;    /* pad 3.12 level with pull-down: 1 = Left */
    uint8_t lr_pullup;      /* pad 3.12 level with pull-up: 0 = Right */
    int8_t pmu_err;         /* pmu_read() result for the Centre key, 0 = ok */
    uint32_t pmu2a;         /* PMU 0x2A (bit 1 = Centre) */
};

/* Start the ADC for the ladder. 0 = was running already, 1 = started now,
 * -1 = its clock gate never acknowledged. Safe to call again. */
int keys_init(void);

/* Sample every input (takes ~5.5 ms: two 1 ms pad settles and a PMU
 * read), then turn a sample into K_* bits. */
void keys_sample(struct key_sample *s);
uint32_t keys_decode(const struct key_sample *s);

/* keys_decode(keys_sample()). */
uint32_t keys_read(void);
#endif
