/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Hardware helpers (hw.h). The pad, clock gate and PMU bridge sequences
 * follow the Rockbox YP3 port (gpio-yp3.c, system-sl6801.c, pmu-yp3.c) and
 * auto-rockbox's payload/svc.c; all three are verified on our unit. */
#include "hw.h"

#define DELAY_CAP 100000000u            /* iterations: a stopped counter cannot hang us */
#define GATE_POLLS 1000000u
#define PMU_POLLS 64u
#define PMU_POLL_US 500u

void delay_us(uint32_t us)
{
    uint32_t t0 = now_us();
    for (uint32_t i = 0; i < DELAY_CAP && now_us() - t0 < us; ++i)
        ;
}

void delay_ms(uint32_t ms)
{
    while (ms--)
        delay_us(1000);
}

void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v)
{
    REG(addr) = (REG(addr) & ~(mask << shift)) | ((v & mask) << shift);
}

/* Pad registers in a bank: four 32-bit mux words (4 bits per pin), output
 * latch set/clear, and three 2-bit fields per pin (16 pins per word):
 * direction at +0x14, pull A at +0x24, pull B at +0x2c. */
void pad_cfg(uint32_t bank, uint32_t pin, uint32_t mux, int level, uint32_t dir,
             uint32_t a, uint32_t b)
{
    uint32_t base = GPIO_BANK(bank), sh = (pin & 15u) * 2u, word = (pin >> 4) * 4u;
    field(base + (pin >> 3) * 4u, (pin & 7u) * 4u, 0xfu, mux);
    REG(level ? GPIO_SET(bank) : GPIO_CLEAR(bank)) = 1u << pin;
    field(base + 0x14u + word, sh, 3u, dir);
    field(base + 0x24u + word, sh, 3u, a);
    field(base + 0x2cu + word, sh, 3u, b);
}

int gate_on(uint32_t id)
{
    uint32_t bit = 1u << (id % 32u);
    if ((REG(CLK_GATE_REQ(id)) & bit) && (REG(CLK_GATE_ACK(id)) & bit))
        return 1;
    REG(CLK_GATE_REQ(id)) |= bit;
    REG(CLK_GATE_ACK(id)) |= bit;
    __asm volatile("dsb" ::: "memory");
    for (uint32_t i = 0; i < GATE_POLLS; ++i)
        if (REG(CLK_GATE_ACK(id)) & bit)
            return 1;
    return 0;
}

void gate_off(uint32_t id)
{
    uint32_t bit = 1u << (id % 32u);
    REG(CLK_GATE_ACK(id)) &= ~bit;
    REG(CLK_GATE_REQ(id)) &= ~bit;
}

/* Write the command word, check it latched, then set START and wait for
 * the bridge to clear it. */
static int pmu_xfer(uint32_t cmd)
{
    if ((REG(PMU_CMD) & PMU_START) || (REG(PMU_STATUS) & PMU_STATUS_ERROR))
        return 1;
    REG(PMU_CMD) = cmd;
    if (REG(PMU_CMD) != cmd)
        return 2;
    REG(PMU_CMD) = cmd | PMU_START;
    for (unsigned poll = 0; poll < PMU_POLLS; ++poll) {
        delay_us(PMU_POLL_US);
        uint32_t v = REG(PMU_CMD);
        if (v & PMU_START)
            continue;
        if (v != cmd)
            return 3;
        return (REG(PMU_STATUS) & PMU_STATUS_ERROR) ? 4 : 0;
    }
    return 5;
}

int pmu_read(uint32_t index, uint32_t *value)
{
    int rc = pmu_xfer((index << 8) | PMU_CMD_READ);
    if (!rc)
        *value = REG(PMU_RDATA) & 0xffu;
    return rc;
}

int pmu_write(uint32_t index, uint32_t value)
{
    REG(PMU_WDATA) = value & 0xffu;
    return pmu_xfer((index << 8) | PMU_CMD_WRITE);
}
