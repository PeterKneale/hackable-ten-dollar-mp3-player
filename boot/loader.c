/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Flash loader: starts the MP3 player at power on.
 *
 * The stock bootloader runs only 4 KiB from flash (0xE430), so this loader
 * sits there and copies the player image from flash 0x1A4000 into SRAM at
 * 0x840000, checks its CRC, and jumps to the player's run entry (+4), the
 * same entry `./yp3 player` uses. A bad or missing image shows an error.
 *
 * Image at IMG_FLASH: a 64-byte header {"YP3P", length, crc32, load address,
 * zeros}
 * then the player binary (tools/flashimg.py writes it).
 *
 * SPI NOR reads use the controller set-up and transfer sequence from
 * svc/svc.c (auto-rockbox), trimmed to reads. */
#include <stdint.h>
#include "lcd.h"

#define R32(a)   (*(volatile uint32_t *)(uintptr_t)(a))
#define W32(a,v) (*(volatile uint32_t *)(uintptr_t)(a) = (uint32_t)(v))

#define IMG_FLASH  0x1a4000u
#define IMG_MAGIC  0x50335059u      /* "YP3P" */
#define LOAD_ADDR  0x840000u
#define LOAD_MAX   0x38000u         /* up to the player's stack */
#define CHUNK      64u

#define SPIC    0x30000000u
#define DONE    2u
#define START   0x80000000u
#define COMMON  0x00a08000u
#define WINDOW  16384u
#define TIMER   0x40082104u

static inline void barrier(void) { __asm volatile("dmb" ::: "memory"); }

static void delay_us(uint32_t us)
{
    uint32_t t0 = R32(TIMER);
    for (uint32_t i = 0; i < 1000000u && R32(TIMER) - t0 < us; ++i)
        ;
}

/* From svc.c: the stock ROM's SPI pin and clock set-up. */
static const uint32_t spi_setup_table[][3] = {
    {0x40081000u, 0x0000000fu, 0x00000002u}, {0x40081038u, 0x80000000u, 0x00000001u},
    {0x40081014u, 0x00000003u, 0x00000001u}, {0x40081024u, 0x00000003u, 0x00000000u},
    {0x4008102cu, 0x00000003u, 0x00000000u}, {0x40081000u, 0x0000f000u, 0x00002000u},
    {0x40081038u, 0x80000000u, 0x00000008u}, {0x40081014u, 0x000000c0u, 0x00000040u},
    {0x40081024u, 0x000000c0u, 0x00000080u}, {0x4008102cu, 0x000000c0u, 0x00000080u},
    {0x40081000u, 0x000000f0u, 0x00000020u}, {0x40081038u, 0x80000000u, 0x00000002u},
    {0x40081014u, 0x0000000cu, 0x00000004u}, {0x40081024u, 0x0000000cu, 0x00000000u},
    {0x4008102cu, 0x0000000cu, 0x00000000u}, {0x40081000u, 0x00000f00u, 0x00000200u},
    {0x40081038u, 0x80000000u, 0x00000004u}, {0x40081014u, 0x00000030u, 0x00000010u},
    {0x40081024u, 0x00000030u, 0x00000000u}, {0x4008102cu, 0x00000030u, 0x00000000u},
    {0x40081000u, 0x00f00000u, 0x00f00000u}, {0x40081038u, 0x80000000u, 0x00000020u},
    {0x40081014u, 0x00000c00u, 0x00000400u}, {0x40081024u, 0x00000c00u, 0x00000800u},
    {0x4008102cu, 0x00000c00u, 0x00000800u}, {0x40081000u, 0x000f0000u, 0x000f0000u},
    {0x40081038u, 0x80000000u, 0x00000010u}, {0x40081014u, 0x00000300u, 0x00000100u},
    {0x40081024u, 0x00000300u, 0x00000200u}, {0x4008102cu, 0x00000300u, 0x00000200u},
    {0x400800a0u, 0x00000001u, 0x00000000u}, {0x400800a0u, 0x00000f00u, 0x00000500u},
    {0x400800a0u, 0x00000000u, 0x00000001u},
};

static void spi_ensure(void)
{
    if (R32(SPIC) == 1u && R32(SPIC + 0x20) == 0x02a09503u)
        return;                     /* left set up by the bootloader */
    W32(0x40080070u, R32(0x40080070u) | 2u);
    W32(0x40080060u, R32(0x40080060u) | 2u);
    delay_us(200);
    for (unsigned i = 0; i < sizeof spi_setup_table / sizeof spi_setup_table[0]; ++i) {
        uint32_t a = spi_setup_table[i][0], m = spi_setup_table[i][1], v = spi_setup_table[i][2];
        W32(a, (m & 0x80000000u) ? v : ((R32(a) & ~m) | v));
    }
    W32(SPIC, 1);
    W32(SPIC + 0x20, 0x02a09503u);
    W32(0x30000204u, R32(0x30000204u) | 0x100u);
    barrier();
}

/* One 64-byte read into SRAM (DMA). 0 ok. */
static int flash_read(uint32_t addr, uint32_t buf)
{
    uint32_t i;
    if ((R32(SPIC + 0x0c) & DONE) || (R32(SPIC + 0x10) & START))
        return 1;
    W32(SPIC + 0x14, CHUNK - 1);
    W32(SPIC + 0x18, addr);
    W32(SPIC + 0x1c, buf);
    barrier();
    W32(SPIC + 0x10, 0x00401503u | COMMON | START);
    for (i = 0; i < WINDOW && !(R32(SPIC + 0x0c) & DONE); ++i) ;
    if (i == WINDOW) return 2;
    barrier();
    W32(SPIC + 0x0c, DONE);
    barrier();
    for (i = 0; i < WINDOW && (R32(SPIC + 0x0c) & DONE); ++i) ;
    if (i == WINDOW) return 2;
    for (i = 0; i < WINDOW && (R32(SPIC + 0x10) & START); ++i) ;
    if (i == WINDOW) return 2;
    barrier();
    return 0;
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; ++k)
            c = c >> 1 ^ (0xedb88320u & -(c & 1u));
    }
    return ~c;
}

static void fail(const char *why, uint32_t code)
{
    static const char hex[] = "0123456789abcdef";
    char num[11] = "0x";
    for (int i = 0; i < 8; ++i)
        num[2 + i] = hex[code >> (28 - 4 * i) & 15];
    lcd_init();
    fill(0, 0, W, H, RGB565(128, 0, 0));
    backlight(60);
    text(4, 40, "Loader:", 1, 0xffff, RGB565(128, 0, 0));
    text(4, 56, why, 1, 0xffff, RGB565(128, 0, 0));
    text(4, 72, num, 1, 0xffff, RGB565(128, 0, 0));
    text(4, 104, "Down+RESET, then", 1, 0xffff, RGB565(128, 0, 0));
    text(4, 116, "./yp3 install", 1, 0xffff, RGB565(128, 0, 0));
}

static uint32_t hdr[CHUNK / 4] __attribute__((aligned(4)));

void loader_main(void)
{
    spi_ensure();
    if (flash_read(IMG_FLASH, (uint32_t)(uintptr_t)hdr))
        return fail("flash read failed", 0);
    uint32_t len = hdr[1], want = hdr[2];
    if (hdr[0] != IMG_MAGIC || hdr[3] != LOAD_ADDR || !len || len > LOAD_MAX)
        return fail("no player in flash", hdr[0]);
    for (uint32_t off = 0; off < len; off += CHUNK)
        if (flash_read(IMG_FLASH + 64u + off, LOAD_ADDR + off))
            return fail("flash read failed", off);
    uint32_t got = crc32((const uint8_t *)(uintptr_t)LOAD_ADDR, len);
    if (got != want)
        return fail("player CRC bad", got);
    __asm volatile("dsb\n isb" ::: "memory");
    ((void (*)(void))(uintptr_t)(LOAD_ADDR + 4u + 1u))();   /* run entry, Thumb */
}
