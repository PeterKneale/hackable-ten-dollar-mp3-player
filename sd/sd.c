/* SL6801 SD host, read only, polled: a cut-down port of the Rockbox YP3
 * driver (ref/rockbox/firmware/target/arm/sl6801/yp3/sd-yp3.c), keeping its
 * register values and order. Discovery, then single-block CMD17 reads by the
 * controller's descriptor DMA. Nothing here sends a write command. */
#include "sd.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))

#define COUNTER_LO      0x40082104u     /* 1 MHz free-running */
#define CLK_GATE_ACK(id) (0x40080060u + 4u * ((id) / 32u))
#define CLK_GATE_REQ(id) (0x40080070u + 4u * ((id) / 32u))
#define GATE_SD         0x24u
#define CLK_SEL_11      0x40080080u     /* SD card clock */
#define CLK_SEL_24      0x400800b8u
#define CLK_SEL_ENABLE  (1u << 0)
#define GPIO_BANK(b)    (0x40081000u + 0x40u * (b))

#define SD_CTRL       0x40003000u
#define SD_CTRL_RESET_ALL  0x7u
#define SD_CTRL_BIT2       (1u << 2)
#define SD_CTRL_DMA        (1u << 25)
#define SD_CTRL_MODE_MASK  0xc0000000u
#define SD_CTRL_MODE_1     0x40000000u
#define SD_CMD        0x40003004u
#define SD_ARG        0x40003008u
#define CMD_START     0x80000000u
#define SD_CMD_BIT21_ONLY 0x00200000u
#define SD_BLEN       0x4000300cu
#define SD_BCNT       0x40003010u
#define SD_TIMEOUT    0x40003014u
#define SD_WIDTH      0x40003018u
#define SD_WIDTH_4BIT (1u << 0)
#define SD_EVENT      0x40003034u
#define SD_EVENT_CMD_DONE  (1u << 2)
#define SD_EVENT_DATA_DONE (1u << 3)
#define EVENT_ERROR   ((1u << 8) | (1u << 9))
#define SD_EVENT_ACK_ALL   0xbfc6u
#define SD_EVENT_KEEP ((1u << 31) | SD_EVENT_CMD_DONE)
#define SD_EVENT_ERRORS    0xbfc2u
#define SD_EVENT_ERRORS_R3 0xbf80u
#define SD_RESP0      0x40003038u
#define SD_STATUS     0x40003048u
#define RESP_INDEX(v) (((v) >> 11) & 0x3fu)
#define SD_DMA_CTRL   0x40003080u
#define SD_DMA_CTRL_ENABLE (1u << 7)
#define SD_DMA_CTRL_ON     0x83u
#define SD_DMA_START  0x40003084u
#define SD_DMA_DESC   0x40003088u
#define SD_DMA_STATUS 0x4000308cu
#define SD_DMA_IEN    0x40003090u
#define SD_DMA_TX_DONE (1u << 0)
#define SD_DMA_RX_DONE (1u << 1)
#define SD_DMA_STATUS_BIT13 (1u << 13)
#define SD_REG_100    0x40003100u
#define SD_REG_100_BIT1 (1u << 1)

#define SD_CLK_SOURCE_BIT (1u << 4)
#define SD_CLK_DIV_MASK   ((15u << 16) | (1u << 8))
#define SD_CLK_DIV_64     ((7u << 16) | (1u << 8))

/* Packed command words (values from stock firmware, via Rockbox) */
#define CMD0   0xa400u
#define CMD2   0x25c2u
#define CMD3   0x2543u
#define ACMD6  0x2446u
#define CMD7   0x2547u
#define CMD8   0x2548u
#define CMD9   0x25c9u
#define CMD13  0x254du
#define CMD16  0x2550u
#define CMD17  0x2351u
#define CMD24  0x2758u
#define ACMD41 0x2569u
#define CMD55  0x2577u

#define R1_CARD_ERROR  0xfdfd8008u
#define R1_CARD_LOCKED (1u << 25)
#define R6_ERROR       0xe000u
#define R1_READY       (1u << 8)
#define R1_STATE(r)    (((r) >> 9) & 15u)
#define R1_STATE_TRAN  4u
#define CMD8_ARG       0x1aau
#define ACMD41_ARG     0x40ff8000u
#define OCR_READY      (1u << 31)

#define RST_BUDGET     1024u
#define CMD_BUDGET     1024u
#define OCR_BUDGET     1000u
#define POLL_LIMIT     65536u
#define DATA_POLL_LIMIT 4194304u

static uint32_t dma_desc[4] __attribute__((aligned(16)));

static void delay_us(uint32_t us)
{
    uint32_t t0 = REG(COUNTER_LO);
    for (uint32_t i = 0; i < 10000000u && REG(COUNTER_LO) - t0 < us; ++i)
        ;
}

static void field(uint32_t addr, uint32_t shift, uint32_t mask, uint32_t v)
{
    REG(addr) = (REG(addr) & ~(mask << shift)) | ((v & mask) << shift);
}

/* As gpio-yp3.c yp3_pin_config: mux, output latch low, dir, pull A/B */
static void pad(uint32_t bank, uint32_t pin, uint32_t mux, uint32_t dir, uint32_t a, uint32_t b)
{
    uint32_t base = GPIO_BANK(bank), sh = (pin & 15u) * 2u;
    field(base + (pin >> 3) * 4u, (pin & 7u) * 4u, 0xfu, mux);
    REG(base + 0x38u) = 1u << pin;
    field(base + 0x14u + (pin >> 4) * 4u, sh, 3u, dir);
    field(base + 0x24u + (pin >> 4) * 4u, sh, 3u, a);
    field(base + 0x2cu + (pin >> 4) * 4u, sh, 3u, b);
}

static int gate_on(uint32_t id)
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

static void gate_off(uint32_t id)
{
    uint32_t bit = 1u << (id % 32u);
    REG(CLK_GATE_ACK(id)) &= ~bit;
    REG(CLK_GATE_REQ(id)) &= ~bit;
}

static void setup_clock_and_pins(void)
{
    /* Pads 3.4-3.9, mux 0xb, dir 1. Pulls: 3.4 code 8 (A=2 B=0), 3.5 none,
     * 3.6-3.9 up (A=2 B=2). Order as Rockbox: 3.4, 3.6-3.9, then 3.5. */
    uint32_t v = REG(CLK_SEL_11);
    v &= ~(SD_CLK_DIV_MASK | SD_CLK_SOURCE_BIT);
    v |= SD_CLK_DIV_64 | CLK_SEL_ENABLE;
    REG(CLK_SEL_11) = v;
    REG(CLK_SEL_24) |= CLK_SEL_ENABLE;
    pad(3, 4, 0xbu, 1, 2, 0);
    for (uint32_t pin = 6; pin <= 9; ++pin)
        pad(3, pin, 0xbu, 1, 2, 2);
    pad(3, 5, 0xbu, 1, 0, 0);
}

/* Cold-path waits are bounded by time, not register reads: in ROM USB mode
 * the CPU clock differs from Rockbox's, so its read budgets do not carry over. */
#define COLD_WAIT_US 100000u
static uint32_t fail_detail;    /* which wait failed, for sd_init's step */

static int wait_cmd_idle(void)
{
    uint32_t t0 = REG(COUNTER_LO);
    while (REG(COUNTER_LO) - t0 < COLD_WAIT_US)
        if ((REG(SD_CMD) & CMD_START) == 0)
            return 1;
    return 0;
}

static int controller_reset(void)
{
    uint32_t n;
    REG(SD_CTRL) |= SD_CTRL_RESET_ALL;
    for (n = 0; n < RST_BUDGET; n++)
        if ((REG(SD_CTRL) & SD_CTRL_BIT2) == 0u)
            break;
    if (n == RST_BUDGET)
        return SD_E_TIMEOUT;
    REG(SD_CTRL) &= ~SD_CTRL_DMA;
    REG(SD_DMA_CTRL) &= ~SD_DMA_CTRL_ENABLE;
    REG(SD_CTRL) = (REG(SD_CTRL) & ~SD_CTRL_MODE_MASK) | SD_CTRL_MODE_1;
    REG(SD_CMD) = CMD_START | SD_CMD_BIT21_ONLY;
    if (!wait_cmd_idle()) { fail_detail = 4; return SD_E_TIMEOUT; }
    if (REG(SD_EVENT) & (EVENT_ERROR | SD_EVENT_CMD_DONE))
        return SD_E_STATUS;
    REG(SD_REG_100) |= SD_REG_100_BIT1;
    REG(SD_TIMEOUT) = 0xffffffffu;
    return SD_OK;
}

static int check_response(uint32_t id, uint32_t last)
{
    if (id == 41u)
        return (last & SD_EVENT_ERRORS_R3) ? SD_E_STATUS : SD_OK;
    if (last & SD_EVENT_ERRORS)
        return SD_E_STATUS;
    if (id == 0u || id == 2u || id == 9u)
        return SD_OK;
    if (RESP_INDEX(REG(SD_STATUS)) != id)
        return SD_E_RESPONSE;
    uint32_t r = REG(SD_RESP0);
    if (id == 3u)
        return (r & R6_ERROR) ? SD_E_R1 : SD_OK;
    if (id == 8u)
        return SD_OK;
    return (r & R1_CARD_ERROR) ? SD_E_R1 : SD_OK;
}

static int cold_command(uint32_t id, uint32_t packed, uint32_t arg, uint32_t *r0)
{
    uint32_t v, last = 0;
    uint32_t t0;
    if (!wait_cmd_idle()) { fail_detail = 1; return SD_E_TIMEOUT; }
    REG(SD_ARG) = arg;
    REG(SD_CMD) = packed | CMD_START;
    if (!wait_cmd_idle()) { fail_detail = 2; return SD_E_TIMEOUT; }
    (void)v;
    for (t0 = REG(COUNTER_LO); REG(COUNTER_LO) - t0 < COLD_WAIT_US; ) {
        last = REG(SD_EVENT);
        if (last & SD_EVENT_CMD_DONE)
            break;
    }
    if (!(last & SD_EVENT_CMD_DONE)) { fail_detail = 3; return SD_E_TIMEOUT; }
    int status = check_response(id, last);
    REG(SD_EVENT) = SD_EVENT_ACK_ALL;
    if (status)
        return status;
    if (r0)
        *r0 = REG(SD_RESP0);
    return SD_OK;
}

static uint32_t csd_bits(const uint32_t w[4], unsigned hi, unsigned width)
{
    uint32_t value = 0;
    for (unsigned b = 0; b < width; b++) {
        unsigned bit = hi - b, wi = (127u - bit) / 32u, shift = bit & 31u;
        value = (value << 1) | ((w[wi] >> shift) & 1u);
    }
    return value;
}

static int csd_capacity(const uint32_t csd[4], uint32_t *sectors)
{
    uint32_t structure = csd_bits(csd, 127, 2);
    if (structure == 1u) {
        uint32_t size = csd_bits(csd, 69, 22);
        if (size >= 0x3fffffu)
            return SD_E_UNSUPPORTED;
        *sectors = (size + 1u) * 1024u;
        return SD_OK;
    }
    if (structure != 0u)
        return SD_E_UNSUPPORTED;
    uint32_t size = csd_bits(csd, 73, 12), exp = csd_bits(csd, 49, 3) + csd_bits(csd, 83, 4);
    if (exp >= 7u) {
        exp -= 7u;
        if (exp >= 20u || size + 1u > (0xffffffffu >> exp))
            return SD_E_UNSUPPORTED;
        *sectors = (size + 1u) << exp;
    } else {
        *sectors = (size + 1u) >> (7u - exp);
    }
    return *sectors ? SD_OK : SD_E_UNSUPPORTED;
}

static int controller_idle(void)
{
    return (REG(SD_CMD) & CMD_START) == 0u &&
           (REG(SD_DMA_CTRL) & SD_DMA_CTRL_ENABLE) == 0u &&
           (REG(SD_DMA_STATUS) & ~SD_DMA_STATUS_BIT13) == 0u &&
           REG(SD_EVENT) == 0u && REG(SD_REG_100) == 0u;
}

/* Divider 64 -> 1 with the clock stopped, as select_data_clock() */
static int select_data_clock(void)
{
    uint32_t before = REG(CLK_SEL_11), value;
    if ((before & (SD_CLK_DIV_MASK | SD_CLK_SOURCE_BIT | CLK_SEL_ENABLE)) !=
        (SD_CLK_DIV_64 | CLK_SEL_ENABLE))
        return SD_E_STATE;
    REG(CLK_SEL_11) = before & ~CLK_SEL_ENABLE;
    value = REG(CLK_SEL_11);
    if (value != (before & ~CLK_SEL_ENABLE))
        return SD_E_STATE;
    REG(CLK_SEL_11) = value & ~SD_CLK_DIV_MASK;
    for (volatile int i = 0; i < 100; ++i)
        ;
    value = REG(CLK_SEL_11);
    if (value != (before & ~(SD_CLK_DIV_MASK | CLK_SEL_ENABLE)))
        return SD_E_STATE;
    REG(CLK_SEL_11) = value | CLK_SEL_ENABLE;
    return REG(CLK_SEL_11) == (before & ~SD_CLK_DIV_MASK) ? SD_OK : SD_E_STATE;
}

/* Short command after discovery, as send_command(): R1 checked */
static int command(uint32_t packed, uint32_t index, uint32_t arg, uint32_t *resp)
{
    uint32_t n;
    for (n = 0; n < POLL_LIMIT && (REG(SD_CMD) & CMD_START); ++n)
        ;
    if (n == POLL_LIMIT)
        return SD_E_TIMEOUT;
    REG(SD_ARG) = arg;
    REG(SD_CMD) = CMD_START | packed;
    for (n = 0; n < POLL_LIMIT && (REG(SD_CMD) & CMD_START); ++n)
        ;
    if (n == POLL_LIMIT)
        return SD_E_TIMEOUT;
    for (n = 0; n < POLL_LIMIT; ++n) {
        uint32_t event = REG(SD_EVENT);
        if (event & EVENT_ERROR)
            return SD_E_STATUS;
        if (event & SD_EVENT_CMD_DONE)
            break;
    }
    if (n == POLL_LIMIT)
        return SD_E_TIMEOUT;
    if (RESP_INDEX(REG(SD_STATUS)) != index)
        return SD_E_RESPONSE;
    *resp = REG(SD_RESP0);
    if (*resp & (R1_CARD_ERROR | R1_CARD_LOCKED))
        return SD_E_R1;
    REG(SD_EVENT) = EVENT_ERROR | SD_EVENT_CMD_DONE;
    return SD_OK;
}

#define STEP(n) do { card->step = (n); } while (0)
/* On failure the step word gets the failing wait in its upper half and the
 * EVENT register in card->ocr, for diagnosis. */
#define TRY(x) do { int rc_ = (x); if (rc_) { card->step |= fail_detail << 16; \
                    card->ocr = REG(SD_EVENT); return rc_; } } while (0)

int sd_init(struct sd_card *card)
{
    uint32_t r = 0, ocr = 0, i, rca, ccs;

    fail_detail = 0;
    STEP(1);
    setup_clock_and_pins();
    REG(SD_WIDTH) &= ~SD_WIDTH_4BIT;
    gate_off(GATE_SD);
    delay_us(5000);
    if (!gate_on(GATE_SD))
        return SD_E_TIMEOUT;
    STEP(2);
    TRY(controller_reset());
    STEP(3);  TRY(cold_command(0, CMD0, 0, 0));
    STEP(4);  TRY(cold_command(8, CMD8, CMD8_ARG, &r));
    if ((r & 0xfffu) != CMD8_ARG)
        return SD_E_RESPONSE;   /* v1 cards (no CMD8) are not supported, as Rockbox */
    STEP(5);
    for (i = 0; i < OCR_BUDGET; i++) {
        TRY(cold_command(55, CMD55, 0, &r));
        TRY(cold_command(41, ACMD41, ACMD41_ARG, &r));
        ocr = r;
        if (r & OCR_READY)
            break;
    }
    if (i == OCR_BUDGET)
        return SD_E_TIMEOUT;
    ccs = (ocr >> 30) & 1u;
    STEP(6);  TRY(cold_command(2, CMD2, 0, &r));
    STEP(7);  TRY(cold_command(3, CMD3, 0, &r));
    rca = r >> 16;
    if (!rca)
        return SD_E_RESPONSE;
    STEP(8);  TRY(cold_command(9, CMD9, rca << 16, &r));
    for (i = 0; i < 4u; i++)
        card->csd[i] = REG(SD_RESP0 + (3u - i) * 4u);
    TRY(csd_capacity(card->csd, &card->sectors));
    if (ccs && csd_bits(card->csd, 127, 2) != 1u)
        return SD_E_RESPONSE;
    STEP(9);  TRY(cold_command(7, CMD7, rca << 16, &r));
    if (!ccs) {
        STEP(10); TRY(cold_command(16, CMD16, 512, &r));
    }
    STEP(11); TRY(cold_command(55, CMD55, rca << 16, &r));
    STEP(12); TRY(cold_command(6, ACMD6, 2, &r));
    REG(SD_WIDTH) |= SD_WIDTH_4BIT;
    STEP(13); TRY(cold_command(13, CMD13, rca << 16, &r));
    if (!(r & R1_READY) || R1_STATE(r) != R1_STATE_TRAN)
        return SD_E_RESPONSE;
    card->ocr = ocr;
    card->rca = rca;
    card->sector_addressed = ccs;

    /* bind_card(): +0x100 back to 0, full data clock, fresh CMD13 */
    STEP(14);
    if (REG(SD_REG_100) != SD_REG_100_BIT1)
        return SD_E_STATE;
    REG(SD_REG_100) = 0;
    if (!controller_idle() || (REG(SD_CTRL) & SD_CTRL_DMA))
        return SD_E_STATE;
    STEP(15); TRY(select_data_clock());
    STEP(16); TRY(command(CMD13, 13, rca << 16, &r));
    if (!(r & R1_READY) || R1_STATE(r) != R1_STATE_TRAN)
        return SD_E_R1;
    STEP(17);
    return controller_idle() ? SD_OK : SD_E_STATE;
}

static void dma_stop(void)
{
    REG(SD_CTRL) &= ~SD_CTRL_DMA;
    REG(SD_DMA_CTRL) &= ~SD_DMA_CTRL_ENABLE;
    uint32_t status = REG(SD_DMA_STATUS);
    if (status)
        REG(SD_DMA_STATUS) = status;
}

/* dma_transfer() for one block: CMD17 read or CMD24 write */
static int xfer(const struct sd_card *card, uint32_t lba, void *buf, int write)
{
    uint32_t r = 0, seen = 0, n;
    int rc, moved = 0;

    if (((uintptr_t)buf & 3u) || lba >= card->sectors)
        return SD_E_ARG;
    if (!controller_idle() || (REG(SD_CTRL) & SD_CTRL_DMA))
        return SD_E_STATE;
    REG(SD_TIMEOUT) = 0xffffffffu;
    REG(SD_BLEN) = 512;
    REG(SD_BCNT) = 512;
    dma_desc[0] = 0x10u;
    dma_desc[1] = 512;
    dma_desc[2] = (uint32_t)(uintptr_t)buf;
    dma_desc[3] = (uint32_t)(uintptr_t)dma_desc;
    REG(SD_DMA_CTRL) |= SD_DMA_CTRL_ON;
    REG(SD_DMA_IEN) = 3u;
    REG(SD_DMA_DESC) = (uint32_t)(uintptr_t)dma_desc;
    REG(SD_CTRL) |= SD_CTRL_DMA;
    rc = command(write ? CMD24 : CMD17, write ? 24u : 17u,
                 card->sector_addressed ? lba : lba << 9, &r);
    if (rc) {
        dma_stop();
        REG(SD_REG_100) &= ~SD_REG_100_BIT1;
        return rc;
    }
    dma_desc[0] |= 0x80000000u;
    __asm volatile("dsb" ::: "memory");
    REG(SD_DMA_START) = 1u;
    for (n = 0; n < DATA_POLL_LIMIT; ++n) {
        uint32_t event = REG(SD_EVENT);
        if (event & EVENT_ERROR) {
            rc = SD_E_STATUS;
            break;
        }
        seen |= event & SD_EVENT_DATA_DONE;
        uint32_t status = REG(SD_DMA_STATUS);
        if (status)
            REG(SD_DMA_STATUS) = status;
        if (status & (write ? SD_DMA_TX_DONE : SD_DMA_RX_DONE))
            moved = 1;
        if (moved && seen)
            break;
    }
    if (!rc && !(moved && seen))
        rc = SD_E_TIMEOUT;
    dma_stop();
    REG(SD_REG_100) &= ~SD_REG_100_BIT1;
    if (rc)
        return rc;
    REG(SD_EVENT) = REG(SD_EVENT) & ~SD_EVENT_KEEP;
    if (write) {
        /* Card busy programming: CMD13 until READY + TRAN, >= 1 s budget. */
        for (n = 0;; ++n) {
            if (n == 10000u)
                return SD_E_TIMEOUT;
            rc = command(CMD13, 13, card->rca << 16, &r);
            if (rc)
                return rc;
            if ((r & R1_READY) && R1_STATE(r) == R1_STATE_TRAN)
                break;
            delay_us(100);
        }
    }
    return controller_idle() ? SD_OK : SD_E_STATE;
}

int sd_read(const struct sd_card *card, uint32_t lba, void *buf)
{
    return xfer(card, lba, buf, 0);
}

int sd_write(const struct sd_card *card, uint32_t lba, const void *buf)
{
    return xfer(card, lba, (void *)(uintptr_t)buf, 1);
}
