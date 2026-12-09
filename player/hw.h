/* Shared helpers for the player's drivers. */
#ifndef YP3_HW_H
#define YP3_HW_H
#include <stdint.h>

#ifndef REG
#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#endif
#define COUNTER_LO 0x40082104u     /* 1 MHz free-running */

static inline uint32_t now_us(void) { return REG(COUNTER_LO); }
void delay_us(uint32_t us);
void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v);
/* Pad: mux, output latch level, dir code, pull fields A and B (gpio-yp3.c codes) */
void pad_cfg(uint32_t bank, uint32_t pin, uint32_t mux, int level, uint32_t dir,
             uint32_t a, uint32_t b);
int gate_on(uint32_t id);
void gate_off(uint32_t id);
/* PMU bridge read (svc.c), 0 = ok */
int pmu_read(uint32_t index, uint32_t *value);
int pmu_write(uint32_t index, uint32_t value);

#endif
