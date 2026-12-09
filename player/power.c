/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Battery level and the software clock.
 *
 * Battery: ask the PMU for a conversion (register 0x47 bit 4), wait 20 ms,
 * read 0x2E: mV = 2800 + raw * 14.173. Percent comes from the discharge and
 * rest curves in Rockbox power-yp3.c. External power is 0x2A bit 2.
 *
 * Clock: the PMU's calendar ran ~1.37x fast in ROM USB mode on our unit, so
 * the time of day is kept from the 1 MHz counter instead, set by the host.
 */
#include "power.h"
#include "hw.h"

#define PMU_REG_BATTERY      0x2eu      /* 7-bit conversion result */
#define PMU_REG_47           0x47u      /* bit 4: start a conversion */

int battery_mv(void)
{
    uint32_t ctl, raw;
    if (pmu_read(PMU_REG_47, &ctl) || pmu_write(PMU_REG_47, ctl | 0x10u))
        return 0;
    delay_us(21000);                    /* Rockbox: 2 ms reads stale, 20 ms works */
    int rc = pmu_read(PMU_REG_BATTERY, &raw);
    pmu_write(PMU_REG_47, ctl & ~0x10u);
    if (rc)
        return 0;
    return 2800 + (int)((raw & 0x7fu) * 14173u / 1000u);
}

/* Rockbox's measured curves: during playback, and at rest on USB power
 * (charging or not, the battery then carries no load). */
static const uint16_t discharge[11] = {3350, 3551, 3690, 3791, 3834, 3860,
                                       3890, 3976, 4006, 4021, 4075};
static const uint16_t rest[11] = {3422, 3623, 3762, 3863, 3906, 3932,
                                  3962, 4048, 4078, 4093, 4118};

int battery_percent(int mv, int on_power)
{
    const uint16_t *c = on_power ? rest : discharge;
    if (mv <= c[0])
        return 0;
    if (mv >= c[10])
        return 100;
    int i = 0;
    while (mv >= c[i + 1])
        ++i;
    return i * 10 + (mv - c[i]) * 10 / (c[i + 1] - c[i]);
}

int external_power(void)
{
    uint32_t v;
    return !pmu_read(PMU_REG_POWER_STATUS, &v) && (v & 0x04u);
}

/* The PMU calendar RTC runs ~1.37x fast here (measured 2026-12-09 in ROM
 * USB mode; Rockbox fixes its oscillator in a board set-up we do not run),
 * so the clock counts the 1 MHz crystal counter instead, from the time
 * yp3.py hands over. Call clock_read() at least once an hour (the counter
 * wraps every 71 minutes). */
static struct clock_time base;
static uint32_t secs_of_day, last_us, frac_us;
static int is_set;

void clock_read(struct clock_time *t)
{
    uint32_t now = now_us();
    frac_us += now - last_us;
    last_us = now;
    while (frac_us >= 1000000u) {
        frac_us -= 1000000u;
        if (++secs_of_day == 86400u) {
            secs_of_day = 0;
            base.wday = (uint8_t)((base.wday + 1u) % 7u);
            ++base.day;     /* the date is not shown; no month rollover */
        }
    }
    *t = base;
    if (!is_set) {
        t->year = 0;
        return;
    }
    t->hour = (uint8_t)(secs_of_day / 3600u);
    t->min = (uint8_t)(secs_of_day / 60u % 60u);
    t->sec = (uint8_t)(secs_of_day % 60u);
}

void clock_write(const struct clock_time *t)
{
    base = *t;
    secs_of_day = t->hour * 3600u + t->min * 60u + t->sec;
    last_us = now_us();
    frac_us = 0;
    is_set = 1;
}
