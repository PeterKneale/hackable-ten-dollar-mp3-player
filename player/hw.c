#include "hw.h"

#define CLK_GATE_ACK(id) (0x40080060u + 4u * ((id) / 32u))
#define CLK_GATE_REQ(id) (0x40080070u + 4u * ((id) / 32u))
#define GPIO_BANK(b)    (0x40081000u + 0x40u * (b))
#define PMU_CMD         0x40085104u
#define PMU_OUT         0x40085108u
#define PMU_IN          0x4008510cu
#define PMU_STATUS      0x40085110u
#define PMU_START       0x80000000u

void delay_us(uint32_t us)
{
    uint32_t t0 = now_us();
    for (uint32_t i = 0; i < 100000000u && now_us() - t0 < us; ++i)
        ;
}

void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v)
{
    REG(addr) = (REG(addr) & ~(mask << shift)) | ((v & mask) << shift);
}

void pad_cfg(uint32_t bank, uint32_t pin, uint32_t mux, int level, uint32_t dir,
             uint32_t a, uint32_t b)
{
    uint32_t base = GPIO_BANK(bank), sh = (pin & 15u) * 2u;
    field(base + (pin >> 3) * 4u, (pin & 7u) * 4u, 0xfu, mux);
    REG(base + (level ? 0x34u : 0x38u)) = 1u << pin;
    field(base + 0x14u + (pin >> 4) * 4u, sh, 3u, dir);
    field(base + 0x24u + (pin >> 4) * 4u, sh, 3u, a);
    field(base + 0x2cu + (pin >> 4) * 4u, sh, 3u, b);
}

int gate_on(uint32_t id)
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

void gate_off(uint32_t id)
{
    uint32_t bit = 1u << (id % 32u);
    REG(CLK_GATE_ACK(id)) &= ~bit;
    REG(CLK_GATE_REQ(id)) &= ~bit;
}

/* One bridge transfer: 0 = done, else the step that failed. */
static int pmu_xfer(uint32_t cmd)
{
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
        return (REG(PMU_STATUS) & 0xf000u) ? 4 : 0;
    }
    return 5;
}

int pmu_read(uint32_t index, uint32_t *value)
{
    int rc = pmu_xfer((index << 8) | 0x40000061u);
    if (!rc)
        *value = REG(PMU_IN) & 0xffu;
    return rc;
}

int pmu_write(uint32_t index, uint32_t value)
{
    REG(PMU_OUT) = value & 0xffu;
    return pmu_xfer((index << 8) | 0x40000060u);
}
