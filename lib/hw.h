/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Small hardware helpers every driver uses: time, register fields, pads,
 * clock gates and the PMU bridge. */
#ifndef YP3_HW_H
#define YP3_HW_H
#include <stdint.h>
#include "sl6801.h"

/* Microseconds from the free-running counter. Differences of two readings
 * are right across the 32-bit wrap as long as they are under 71 minutes. */
#ifndef YP3_HOST
static inline uint32_t now_us(void) { return REG(COUNTER_LO); }
#else
uint32_t now_us(void);              /* host builds (tests/) supply their own */
#endif

/* Busy-wait. Bounded by an iteration cap too, in case the counter is not
 * running. */
void delay_us(uint32_t us);
void delay_ms(uint32_t ms);

/* Read-modify-write: set the `mask`-wide field at `shift` in a register. */
void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v);

/* Configure one pad as Rockbox gpio-yp3.c yp3_pin_config() does:
 * mux code (MUX_*), output latch level (0/1), direction code, and the two
 * pull fields. Pull codes (a, b): none (0, 0), up (2, 2), down (1, 3). */
void pad_cfg(uint32_t bank, uint32_t pin, uint32_t mux, int level, uint32_t dir,
             uint32_t a, uint32_t b);

/* Turn a clock gate on (request, then wait for the acknowledge). Returns 1
 * when acknowledged, 0 on timeout. Already-on gates return at once. */
int gate_on(uint32_t id);
void gate_off(uint32_t id);

/* One PMU register transfer through the bridge. 0 = ok, else the step that
 * failed: 1 bridge busy or in error before we started, 2 command did not
 * latch, 3 command changed under us, 4 error after the transfer, 5 timeout
 * (64 polls, 500 us apart). The sequence is auto-rockbox's svc.c. */
int pmu_read(uint32_t index, uint32_t *value);
int pmu_write(uint32_t index, uint32_t value);

#endif
