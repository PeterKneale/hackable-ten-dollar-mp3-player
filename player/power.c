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

/* ---- Power-off ------------------------------------------------------------
 * Rockbox power-yp3.c power_off(), yp3_pmu_off_arm() and clocks_down(),
 * with its hardware notes: the clocks must be down first (else a long-press
 * reset was needed to power on again), and the queued PMU writes take
 * effect only when the core sleeps, so it ends in WFI. On USB power the
 * PMU restarts the chip ~4 s later instead. */
#define PMU_P(o)     (0x40085000u + (o))
#define CLK_CPU      0x40080040u
#define CLK_AHB      0x40080048u
#define CLK_ROOT_REG 0x40080030u
#define CLK_PLL2     0x40080000u
#define CLK_APLL0    0x40080010u
#define CLK_SEL_2B   0x400800a0u
#define CLK_REG_FC   0x400800fcu

static const uint32_t off_selectors[] = {
    0x40080080u, 0x40080084u, 0x40080088u, 0x40080090u, 0x400800b4u, 0x400800c4u,
    0x400800d0u, 0x400800d4u, 0x400800dcu, 0x400800e4u, 0x400800e8u, 0x400800ecu,
    0x400800f0u,
};

static void off_wait(uint32_t us)
{
    for (uint32_t t = now_us(); now_us() - t < us;)
        ;
}

static void off_divider(uint32_t reg, uint32_t clear, uint32_t busy)
{
    REG(reg) &= ~clear;
    off_wait(15);
    for (uint32_t i = 0; i < 10000u && (REG(reg) & busy); ++i)
        ;
}

static void clocks_down(void)
{
    for (unsigned i = 0; i < sizeof off_selectors / sizeof off_selectors[0]; ++i)
        REG(off_selectors[i]) &= ~1u;
    REG(CLK_CPU) &= ~3u;
    REG(CLK_AHB) &= ~3u;
    REG(CLK_SEL_2B) &= ~0x30u;
    off_wait(5);
    off_divider(CLK_CPU, 0x3cu, 1u << 31);
    off_divider(CLK_CPU, 0x7000u, 1u << 30);
    off_divider(CLK_CPU, 0x700000u, 1u << 30);
    off_divider(CLK_AHB, 0xf0u, 1u << 31);
    off_wait(5);
    REG(CLK_ROOT_REG) &= ~((1u << 4) | (1u << 5) | (1u << 6));
    REG(CLK_REG_FC) &= ~0x10u;
    off_wait(5);
    REG(CLK_PLL2) &= ~0xc0010000u;
    REG(CLK_APLL0) &= ~0xc0000000u;
}

static void pmu_update(uint32_t reg, uint32_t clear, uint32_t set)
{
    uint32_t v;
    if (!pmu_read(reg, &v))
        pmu_write(reg, (v & ~clear) | set);
}

/* Debug marker: survives a reset (not a power loss), read in ROM USB mode
 * with ./yp3 read32 0x83c0f0 2. "POFF", then the last step reached. */
#define OFF_MARK 0x83c0f0u
#define OFF_STEP(n) (REG(OFF_MARK + 4u) = (n))

/* Rockbox power-yp3.c yp3_board_setup(), run here just before the off.
 * Rockbox: "Without it a power-off restarted the chip warm ... Which write
 * matters is not known, so all are kept" - our symptom exactly. Left out:
 * the core LDO switch and core voltage (they matter only while running). */
static void board_setup(void)
{
    pmu_write(0x2f, 0);
    pmu_write(0x19, 0xe5);                      /* wake/event masks */
    pmu_write(0x1a, 0x83);
    pmu_write(0x4b, 0xff);
    pmu_write(0x20, 0x2f);                      /* reset register: normal */
    pmu_write(0x22, 0);
    pmu_update(0x00, 0x06, 0);
    pmu_update(0x03, (uint8_t)~0x5du, 0xa0);    /* 3.3 V */
    pmu_update(0x2c, 0, 0x04);                  /* rail 3 */
    pmu_update(0x24, 0x3f, 0x04);               /* long-press reset 8 s */
    REG(PMU_P(0xac)) = 0x30u;
    REG(PMU_P(0xa4)) |= 0x02u;
    REG(PMU_P(0xa4)) |= 0x01u;
    REG(PMU_P(0xa4)) |= 0x10u;
    REG(PMU_P(0xa4)) = (REG(PMU_P(0xa4)) & ~0x60u) | 0x40u;
    REG(PMU_P(0xbc)) = 0x8020u;
    pmu_update(0x00, 0xc0, 0x80);               /* state: run */
    pmu_update(0x1b, 0, 0x80);                  /* pulse */
    pmu_update(0x1b, 0x80, 0);
    /* Sequencer step times in slow-clock periods. */
    uint32_t hz = 0;
    for (uint32_t i = 0; i < 20000u && !(hz = REG(PMU_P(0x84))); ++i)
        off_wait(1);
    uint32_t d = hz ? 1000000u / hz : 0;
    if (d) {
        REG(PMU_P(0xdc)) = (3000u / d) | 0x0a358000u;
        REG(PMU_P(0xe0)) = ((500u / d) << 24) | 0x00800060u;
        REG(PMU_P(0xe4)) = (400u / d) | ((200u / d) << 8) | 0x03700000u;
    }
}

void power_off(void)
{
    __asm volatile("cpsid i" ::: "memory");
    REG(OFF_MARK) = 0x46464f50u;                /* "POFF" */
    OFF_STEP(1);
    REG(0x40083018u) = 0;                       /* watchdog selector: off (Rockbox) */
    /* Clear any ROM recovery reason so the next power-on boots the
     * firmware: PMU 0x23 bits 7:6, then PMU 0 bit 0 (high bits first). */
    uint32_t v;
    if (!pmu_read(0x23, &v) && !pmu_write(0x23, v & ~0xc0u) && !pmu_read(0x00, &v))
        pmu_write(0x00, v & ~1u);

    /* Acknowledge the PMU events (read, write the value back): charger 0x30,
     * Centre key 0x31, 0x4a. Rockbox does this all the time; we never did,
     * so a stale key press woke the player again at once (2026-12-09). */
    static const uint8_t events[] = {0x30, 0x31, 0x4a};
    for (unsigned i = 0; i < sizeof events; ++i)
        if (!pmu_read(events[i], &v) && v)
            pmu_write(events[i], v);
    board_setup();
    OFF_STEP(2);
    pmu_update(0x24, 0x03, 0);                  /* key timers */
    clocks_down();
    OFF_STEP(3);
    REG(PMU_P(0x60)) = 1;
    REG(PMU_P(0xd8)) &= ~0x6u;
    pmu_update(0x00, 0xc0, 0);                  /* state bits */
    for (int i = 0; i < 8; ++i) {
        REG(0xe000e180u + 4u * (uint32_t)i) = 0xffffffffu;   /* NVIC ICER */
        REG(0xe000e280u + 4u * (uint32_t)i) = 0xffffffffu;   /* NVIC ICPR */
    }
    REG(PMU_P(0x80)) &= ~(1u << 31);
    REG(PMU_P(0x80)) = 0xbff00001u;
    uint32_t a = 0;
    pmu_read(0x21, &a);
    uint32_t b = (a & 0xe7u) | 4u;
    REG(PMU_P(0xb0)) = ((a | 3u) << 8) | 0x21u;
    REG(PMU_P(0xd0)) |= 1u;                     /* bit 0 before bit 3, always */
    REG(PMU_P(0xb8)) = (b << 16) | 0x21u | ((b & 0xfbu) << 24);
    pmu_update(0x00, 0, 0x08);
    REG(PMU_P(0xd0)) |= 8u;
    OFF_STEP(4);
    for (;;)
        __asm volatile("dsb\n wfi\n isb" ::: "memory");
}
