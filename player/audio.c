/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Audio out: the SoC's codec at 44.1 kHz stereo, fed by DMA channel 2 from a
 * ring of 1024-frame chunks; the DMA interrupt (IRQ 62) moves to the next
 * chunk. Codec power-up order, PLL and DAC values follow the Rockbox YP3
 * port (audiohw-yp3.c, pcm-yp3.c). Verified by ear on our unit (2026-12-09).
 */
#include "hw.h"
#include "audio.h"

/* Clocks and gates (sl6801.h) */
#define GATE_CODEC_RAM  0x20u
#define GATE_DMA        0x21u
#define GATE_CODEC      0x25u
#define GATE_TRIM       0x58u
#define CLK_SEL_13      0x40080088u
#define CLK_SEL_1B      0x400800dcu
#define CLK_AUDIO_PLL0  0x40080010u
#define CLK_AUDIO_PLL1  0x40080014u
#define AUDIO_PLL0_ENABLE 0xc0000000u
#define SYS_REG_20      0x40000020u
#define TRIM_WORD_28    0x40099028u
#define TRIM_WORD_2C    0x4009902cu

/* Codec (audiohw-yp3.c) */
#define CODEC_CTRL      0x40009000u
#define CODEC_CTRL_OPEN_BITS 0x80000022u
#define DAC_CTRL        0x40009100u
#define DAC_FORMAT      0x40009108u
#define CODEC_DAC_PORT  0x4000910cu
#define DAC_REG_110     0x40009110u
#define DAC_HANDSHAKE   0x40009114u
#define DAC_CH_MODE(c)  (0x40009130u + 0x20u * (c))
#define DAC_CH_REG4(c)  (0x40009134u + 0x20u * (c))
#define DAC_CH_LEVEL(c) (0x40009138u + 0x20u * (c))
#define CODEC_RAM       0x40009400u
#define CODEC_RAM_END   0x40009600u
#define OUT_GAIN        0x40009030u
#define OUT_PATH2       0x4000902cu
#define OUT_BIAS        0x40009040u
#define OUT_CTRL        0x4000904cu
#define OUT_PATH(p)     (0x40009050u + 4u * (p))
#define OUT_TRIM(p)     (0x40009064u + 4u * (p))

/* DMA channel 2 (sl6801.h, pcm-yp3.c) */
#define DMA_CH          2u
#define DMA_BASE        (0x40001000u + 0x40u * DMA_CH)
#define DMA_CONTROL     (DMA_BASE + 0x00u)
#define DMA_SOURCE      (DMA_BASE + 0x04u)
#define DMA_DEST        (DMA_BASE + 0x08u)
#define DMA_COUNT       (DMA_BASE + 0x0cu)
#define DMA_INTMASK     (DMA_BASE + 0x20u)
#define DMA_STATUS      (DMA_BASE + 0x24u)
#define DMA_CONTROL_BIT29  (1u << 29)
#define DMA_CONTROL_ENABLE (1u << 30)
#define DMA_CONFIG_MASK 0x633bf3bfu
#define DMA_CONFIG      ((1u << 5) | (1u << 7) | (2u << 8) | (1u << 12) | (1u << 19) | (2u << 20))
#define DMA_COUNT_BYTES_MASK 0x3ffffu
#define DMA_STATUS_HALF     (1u << 0)
#define DMA_STATUS_COMPLETE (1u << 1)
#define DMA_IRQ         (60u + DMA_CH)

#define NVIC_ISER(n)    (0xE000E100u + 4u * (n))
#define NVIC_ICER(n)    (0xE000E180u + 4u * (n))
#define NVIC_ICPR(n)    (0xE000E280u + 4u * (n))
#define NVIC_IPR(n)     (0xE000E400u + (n))

/* Ring: RING_FRAMES stereo frames, played in CHUNK_FRAMES pieces */
/* 278 ms. Not a power of two: rd/wr are reset by audio_flush() at every
 * track, so their 2^32 wrap (27 h of one track) is never reached. */
#define RING_FRAMES     12288u
#define CHUNK_FRAMES    1024u       /* 23 ms, 4 KiB */
static uint32_t ring[RING_FRAMES] __attribute__((aligned(16)));
static volatile uint32_t wr, rd;        /* frame counters, wrap freely */
static volatile uint32_t playing_len;   /* frames in the DMA now, 0 = idle */
static volatile int paused;
static volatile uint32_t played;

static uint32_t poll_reg(uint32_t addr, uint32_t mask, uint32_t want, uint32_t budget)
{
    while (budget--)
        if ((REG(addr) & mask) == want)
            return 1;
    return 0;
}

static void shared_reset(void)
{
    REG(DAC_CTRL) |= 1u;
    delay_us(20000);
    for (unsigned c = 0; c < 3u; c++)
        REG(DAC_CH_LEVEL(c)) |= 0x1ffu;
    gate_on(GATE_CODEC_RAM);
    REG(SYS_REG_20) |= 1u << 2;
    for (uint32_t a = CODEC_RAM; a < CODEC_RAM_END; a += 4)
        REG(a) = 0;
    REG(SYS_REG_20) &= ~(1u << 2);
    gate_off(GATE_CODEC_RAM);
}

static int pll_setup(void)
{
    if (!poll_reg(CLK_AUDIO_PLL1, 1u << 11, 0, 100000u))
        return 1;
    REG(CLK_AUDIO_PLL0) = (REG(CLK_AUDIO_PLL0) & 0xfc1f0000u) | 0x3040u;
    REG(CLK_AUDIO_PLL1) = (REG(CLK_AUDIO_PLL1) & 0x3800u) | 0x80000400u | (0x186c2u << 14);
    REG(CLK_AUDIO_PLL0) |= AUDIO_PLL0_ENABLE;
    return poll_reg(CLK_AUDIO_PLL0, 1u << 28, 1u << 28, 1000000u) ? 0 : 2;
}

static int dac_open(void)
{
    REG(CODEC_CTRL) |= CODEC_CTRL_OPEN_BITS;
    REG(DAC_REG_110) &= ~0x03ffffffu;
    REG(DAC_CTRL) = (REG(DAC_CTRL) & ~0xf00u) | (8u << 8) | (1u << 1);
    REG(DAC_FORMAT) |= 0x84u;
    REG(DAC_HANDSHAKE) |= 1u << 1;
    if (!poll_reg(DAC_HANDSHAKE, 1u << 1, 0, 1000000u))
        return 1;
    REG(DAC_CH_MODE(0)) = 3u;
    REG(DAC_CH_MODE(1)) = 3u;
    REG(DAC_CH_MODE(2)) = 0;
    for (unsigned c = 0; c < 3u; c++)
        REG(DAC_CH_LEVEL(c)) &= ~0x1ffu;
    return 0;
}

static int analog_open(void)
{
    int rc = dac_open();
    if (rc)
        return rc;
    gate_on(GATE_TRIM);
    if ((REG(CLK_SEL_1B) & ~CLK_SEL_ENABLE) == 0u)
        REG(CLK_SEL_1B) |= CLK_SEL_ENABLE;
    uint32_t w28 = REG(TRIM_WORD_28), w2c = REG(TRIM_WORD_2C);
    uint32_t t0 = ((w2c & 0xfu) << 3) | (w28 >> 29), t1 = (w2c >> 4) & 0x7fu;
    REG(OUT_GAIN) |= 1u << 0;
    REG(OUT_GAIN) |= 1u << 4;
    REG(OUT_BIAS) |= 1u << 9;
    REG(OUT_CTRL) |= 1u << 17;
    REG(OUT_CTRL) |= 1u << 16;
    REG(OUT_BIAS) = (REG(OUT_BIAS) & ~0x30u) | (2u << 4);
    REG(OUT_CTRL) |= 1u << 20;
    REG(OUT_BIAS) |= 1u << 11;
    REG(OUT_PATH(0)) |= 1u << 15;
    REG(OUT_PATH(1)) |= 1u << 15;
    REG(OUT_TRIM(0)) = t0;
    REG(OUT_TRIM(1)) = t1;
    delay_us(10000);
    for (unsigned p = 0; p < 2; p++) {
        REG(OUT_PATH(p)) |= 1u << 28;
        REG(OUT_PATH(p)) |= 1u << 29;
    }
    REG(OUT_CTRL) |= 0x30u;
    REG(OUT_CTRL) |= 0x3u;
    delay_us(10000);
    for (unsigned p = 0; p < 2; p++)
        REG(OUT_PATH(p)) |= 0xfffu;
    delay_us(10000);
    REG(OUT_CTRL) &= ~0x3u;
    REG(OUT_GAIN) &= ~0x1f1f0000u;      /* gain codes 0 (loudest); level is in software */
    return 0;
}

void audio_amp(int on)
{
    /* GPIO1.30: pull-up = on, no pull = off (gpio-yp3.h PIN_AMP_ON/OFF) */
    pad_cfg(1, 30, 0, 0, 0, on ? 2u : 0u, on ? 2u : 0u);
}

static void dma_disable(void)
{
    REG(NVIC_ICER(DMA_IRQ / 32u)) = 1u << (DMA_IRQ % 32u);
    REG(DMA_CONTROL) &= ~DMA_CONTROL_ENABLE;
    __asm volatile("dsb" ::: "memory");
}

static void dma_clear(void)
{
    uint32_t s = REG(DMA_STATUS);
    if (s)
        REG(DMA_STATUS) = s;
    REG(NVIC_ICPR(DMA_IRQ / 32u)) = 1u << (DMA_IRQ % 32u);
}

static void dma_configure(void)
{
    dma_disable();
    dma_clear();
    REG(DMA_CONTROL) = (REG(DMA_CONTROL) & ~DMA_CONFIG_MASK) | DMA_CONFIG;
    REG(DMA_COUNT) = (REG(DMA_COUNT) & ~(0xffu << 24)) | (0xffu << 24);
    REG(DMA_INTMASK) = (REG(DMA_INTMASK) & 0x3ffcu) | ((0x20u << 14) | 2u);
    REG(NVIC_IPR(DMA_IRQ)) = 0x80u;
    dma_clear();
}

static void dma_start(const void *src, uint32_t bytes, int irq)
{
    __asm volatile("dsb" ::: "memory");
    REG(DMA_SOURCE) = (uint32_t)(uintptr_t)src;
    REG(DMA_DEST) = CODEC_DAC_PORT;
    REG(DMA_COUNT) = (REG(DMA_COUNT) & ~DMA_COUNT_BYTES_MASK) | bytes;
    REG(DMA_CONTROL) = (REG(DMA_CONTROL) & ~DMA_CONTROL_BIT29) | DMA_CONTROL_ENABLE;
    __asm volatile("dsb" ::: "memory");
    if (irq)
        REG(NVIC_ISER(DMA_IRQ / 32u)) = 1u << (DMA_IRQ % 32u);
}

int audio_init(void)
{
    audio_amp(0);
    if (!gate_on(GATE_CODEC))
        return 0x101;
    REG(CLK_SEL_13) |= CLK_SEL_ENABLE;
    shared_reset();
    REG(DAC_CTRL) = (REG(DAC_CTRL) & ~0xff000u) | 0x55000u;
    for (unsigned c = 0; c < 3u; c++)
        REG(DAC_CH_REG4(c)) &= ~(1u << 16);
    int rc = pll_setup();
    if (rc)
        return 0x200 | rc;
    rc = analog_open();
    if (rc)
        return 0x300 | rc;
    if (!gate_on(GATE_DMA))
        return 0x401;
    dma_configure();
    wr = rd = played = playing_len = 0;
    paused = 0;
    return 0;
}

uint32_t audio_queued(void) { return wr - rd; }
uint32_t audio_space(void) { return RING_FRAMES - (wr - rd); }
uint32_t audio_played(void) { return played; }

void audio_write(const int16_t *frames, uint32_t n)
{
    const uint32_t *src = (const uint32_t *)frames;
    uint32_t w = wr;
    for (uint32_t i = 0; i < n; ++i)
        ring[(w + i) % RING_FRAMES] = src[i];
    __asm volatile("dmb" ::: "memory");
    wr = w + n;
}

/* Start the next chunk at rd; interrupts off or from the IRQ */
static void start_next(void)
{
    uint32_t q = wr - rd, off = rd % RING_FRAMES;
    if (paused || q < CHUNK_FRAMES || off + CHUNK_FRAMES > RING_FRAMES) {
        playing_len = 0;
        return;
    }
    playing_len = CHUNK_FRAMES;         /* RING_FRAMES is a multiple: no wrap inside */
    dma_start(&ring[off], CHUNK_FRAMES * 4u, 1);
}

void audio_dma_irq(void)
{
    uint32_t s = REG(DMA_STATUS);
    if (s)
        REG(DMA_STATUS) = s;
    if (!playing_len || !(s & DMA_STATUS_COMPLETE))
        return;
    REG(DMA_CONTROL) &= ~DMA_CONTROL_ENABLE;
    rd += playing_len;
    played += playing_len;
    start_next();
}

void audio_kick(void)
{
    __asm volatile("cpsid i" ::: "memory");
    if (!playing_len && !paused && wr - rd >= 2u * CHUNK_FRAMES)
        start_next();
    __asm volatile("cpsie i" ::: "memory");
}

void audio_pause(int p)
{
    paused = p;
    if (!p)
        audio_kick();
}

void audio_flush(void)
{
    __asm volatile("cpsid i" ::: "memory");
    dma_disable();
    dma_clear();
    playing_len = 0;
    /* Back to 0, not rd = wr: chunks must start on a CHUNK_FRAMES boundary
     * or one in each lap of the ring runs past its end into other memory
     * (heard as a loud burst about twice a second after a track change). */
    rd = wr = 0;
    __asm volatile("cpsie i" ::: "memory");
}

int audio_play_blocking(const int16_t *frames, uint32_t n)
{
    dma_disable();
    dma_clear();
    dma_start(frames, n * 4u, 0);
    uint32_t t0 = now_us(), limit = n * 23u + 500000u;   /* 22.7 us a frame, plus slack */
    while (!(REG(DMA_STATUS) & DMA_STATUS_COMPLETE))
        if (now_us() - t0 > limit) {
            dma_disable();
            return -1;
        }
    dma_disable();
    dma_clear();
    return (int)(now_us() - t0);
}

void audio_reset_played(void) { played = 0; }

/* Test op 3: discard decoded audio without playing it */
void audio_drop_all(void) { rd = wr = 0; }
