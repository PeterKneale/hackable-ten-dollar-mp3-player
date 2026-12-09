/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Battery and calendar clock, both in the PMU (Rockbox power-yp3.c,
 * rtc-yp3.c). */
#ifndef YP3_POWER_H
#define YP3_POWER_H
#include <stdint.h>

struct clock_time {
    uint8_t hour, min, sec, day, month, wday;
    uint16_t year;
};

/* Starts a conversion and waits 20 ms. Returns mV, or 0 if the PMU did not
 * answer. */
int battery_mv(void);
int battery_percent(int mv, int on_power);
int external_power(void);           /* USB or charger connected */

void clock_read(struct clock_time *t);
void clock_write(const struct clock_time *t);

/* Switch the player off (Rockbox power_off()). On battery the power drops;
 * holding Centre ~3 s turns it on again. Never returns. */
void power_off(void) __attribute__((noreturn));
#endif
