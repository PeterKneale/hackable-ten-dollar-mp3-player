/* SPDX-License-Identifier: GPL-2.0-or-later */
/* USB mass storage (bulk-only transport, SCSI) for the SD card, polled.
 *
 * The controller is a Mentor MUSB core at 0x40040000 (Rockbox
 * usb-drv-yp3.c, usb-regs-yp3.h, usb-pio-yp3.c). When the player is loaded
 * over USB the boot ROM has powered and clocked it already; started from
 * flash it has not, so board_prepare() first repeats the ROM's USB set-up
 * (Rockbox usb-board-yp3.c). Everything is PIO, polled from usb_msc_run():
 * no interrupts.
 */
#include <string.h>
#include "usb.h"
#include "hw.h"
#include "sd.h"

#include "app.h"

#define USB_BASE 0x40040000u
#define R8(o)  (*(volatile uint8_t *)(uintptr_t)(USB_BASE + (o)))
#define R16(o) (*(volatile uint16_t *)(uintptr_t)(USB_BASE + (o)))
#define R32(o) (*(volatile uint32_t *)(uintptr_t)(USB_BASE + (o)))

#define R_FADDR   0x00u
#define R_POWER   0x01u
#define POWER_SOFTCONN 0x40u
#define R_INTRTX  0x02u
#define R_INTRRX  0x04u
#define R_INTRTXE 0x06u
#define R_INTRRXE 0x08u
#define R_INTRUSB 0x0au
#define R_INTRUSBE 0x0bu
#define R_INDEX   0x0eu
#define R_TXMAXP  0x10u
#define R_TXCSR   0x12u
#define R_RXMAXP  0x14u
#define R_RXCSR   0x16u
#define R_RXCOUNT 0x18u
#define R_FIFO(ep) (0x20u + 4u * (ep))

#define INTRUSB_RESET 0x04u

#define CSR0_OUTPKTRDY 0x01u
#define CSR0_INPKTRDY  0x02u
#define CSR0_SENTSTALL 0x04u
#define CSR0_DATAEND   0x08u
#define CSR0_SETUPEND  0x10u
#define CSR0_SENDSTALL 0x20u
#define CSR0_SVDOUT    0x40u
#define CSR0_SVDSETUP  0x80u

#define IN_PKTRDY   0x0001u
#define IN_NOTEMPTY 0x0002u
#define IN_FLUSH    0x0008u
#define IN_SENDSTALL 0x0010u
#define IN_SENTSTALL 0x0020u
#define IN_CLEARDT  0x0040u
#define IN_MODE     0x2000u     /* every TXCSR write carries it (Rockbox) */
#define OUT_PKTRDY  0x0001u
#define OUT_FLUSH   0x0010u
#define OUT_SENDSTALL 0x0020u
#define OUT_SENTSTALL 0x0040u
#define OUT_CLEARDT 0x0080u

#define MPS 64u
/* EP1 bulk packets. After the ROM, EP1 IN holds only 32 bytes: a 36-byte
 * INQUIRY reply wrapped (bytes 0-3 came back as bytes 32-35), and the MUSB
 * FIFO sizing registers (0x62-0x67) changed nothing. 32 is a legal
 * full-speed bulk size. */
#define BULK_MPS 32u

/* ---- FIFO access (Rockbox usb-pio-yp3.c) ----------------------------- */
static void fifo_write(unsigned ep, const uint8_t *src, uint32_t n)
{
    uint32_t f = R_FIFO(ep);
    for (; n >= 4; n -= 4, src += 4)
        R32(f) = (uint32_t)src[0] | (uint32_t)src[1] << 8 |
                 (uint32_t)src[2] << 16 | (uint32_t)src[3] << 24;
    for (unsigned lane = 0; lane < n; ++lane)
        R8(f + lane) = *src++;
}

/* Tail bytes all come from the FIFO base: byte reads at +1/+2 return
 * garbage (Rockbox). */
static void fifo_read(unsigned ep, uint8_t *dst, uint32_t n)
{
    uint32_t f = R_FIFO(ep);
    for (; n >= 4; n -= 4, dst += 4) {
        uint32_t w = R32(f);
        dst[0] = (uint8_t)w;
        dst[1] = (uint8_t)(w >> 8);
        dst[2] = (uint8_t)(w >> 16);
        dst[3] = (uint8_t)(w >> 24);
    }
    while (n--)
        *dst++ = R8(f);
}

/* ---- descriptors -------------------------------------------------------- */
static const uint8_t dev_desc[18] = {
    18, 1, 0x00, 0x02, 0, 0, 0, MPS,
    0x09, 0x12, 0x01, 0x00,         /* 1209:0001, pid.codes test ID (as Rockbox YP3) */
    0x00, 0x01, 1, 2, 3, 1,
};
static const uint8_t cfg_desc[32] = {
    9, 2, 32, 0, 1, 1, 0, 0x80, 250,            /* bus powered, 500 mA */
    9, 4, 0, 0, 2, 0x08, 0x06, 0x50, 0,         /* mass storage, SCSI, bulk-only */
    7, 5, 0x81, 0x02, BULK_MPS, 0, 0,           /* EP1 IN bulk */
    7, 5, 0x01, 0x02, BULK_MPS, 0, 0,           /* EP1 OUT bulk */
};
static const char *const strings[] = {"YP3 hobby firmware", "YP3 Player SD card", "YP3000000001"};

/* ---- EP0 ------------------------------------------------------------------ */
enum { EP0_IDLE, EP0_TX, EP0_ADDR };
static int ep0_state;
static const uint8_t *ep0_ptr;
static uint32_t ep0_left;
static int ep0_zlp;
static uint8_t ep0_buf[64], new_addr, configured, bus_reset;

/* Next packet of an IN data stage. ep0_zlp: the reply is shorter than the
 * host asked for and a multiple of MPS, so a zero-length packet ends it. */
static void ep0_send_next(void)
{
    uint32_t n = ep0_left < MPS ? ep0_left : MPS;
    fifo_write(0, ep0_ptr, n);
    ep0_ptr += n;
    ep0_left -= n;
    int last = !ep0_left && !(n == MPS && ep0_zlp);
    R16(R_TXCSR) = CSR0_INPKTRDY | (last ? CSR0_DATAEND : 0);
    ep0_state = last ? EP0_IDLE : EP0_TX;
    if (last)
        ep0_zlp = 0;
}

/* Reply to the SETUP with data (already acknowledged with SVDOUT). */
static void ep0_reply(const void *data, uint32_t len, uint32_t wlength)
{
    if (len > wlength)
        len = wlength;
    ep0_ptr = data;
    ep0_left = len;
    ep0_zlp = len < wlength && len % MPS == 0;
    ep0_send_next();
}

static void ep_stall_clear(unsigned ep, int in)
{
    R8(R_INDEX) = (uint8_t)ep;
    if (in)
        R16(R_TXCSR) = IN_MODE | IN_CLEARDT;
    else
        R16(R_RXCSR) = OUT_CLEARDT;
}

static void bot_reset(void);

static void handle_setup(void)
{
    uint8_t s[8];
    R8(R_INDEX) = 0;
    if (R16(R_RXCOUNT) != 8) {
        uint32_t n = R16(R_RXCOUNT);
        fifo_read(0, ep0_buf, n > 64 ? 64 : n);
        R16(R_TXCSR) = CSR0_SVDOUT | CSR0_SENDSTALL;
        return;
    }
    fifo_read(0, s, 8);
    uint8_t type = s[0], req = s[1];
    uint16_t value = (uint16_t)(s[2] | s[3] << 8), index = (uint16_t)(s[4] | s[5] << 8);
    uint16_t wlength = (uint16_t)(s[6] | s[7] << 8);

    if (!wlength) {
        /* No data stage: acknowledge with DATAEND once the reply is known. */
        int ok = 1;
        if (type == 0x00 && req == 5) {                 /* SET_ADDRESS */
            new_addr = (uint8_t)(value & 0x7f);
            R16(R_TXCSR) = CSR0_SVDOUT | CSR0_DATAEND;
            ep0_state = EP0_ADDR;
            return;
        } else if (type == 0x00 && req == 9) {          /* SET_CONFIGURATION */
            configured = (uint8_t)value;
            ep_stall_clear(1, 1);
            ep_stall_clear(1, 0);
            bot_reset();
            R8(R_INDEX) = 0;
        } else if (type == 0x02 && req == 1 && value == 0) {   /* CLEAR_FEATURE halt */
            ep_stall_clear(index & 0x0f, index & 0x80);
            R8(R_INDEX) = 0;
        } else if (type == 0x21 && req == 0xff) {       /* bulk-only mass storage reset */
            bot_reset();
            R8(R_INDEX) = 0;
        } else if (type == 0x01 && req == 11) {         /* SET_INTERFACE */
        } else {
            ok = 0;
        }
        R16(R_TXCSR) = CSR0_SVDOUT | (ok ? CSR0_DATAEND : CSR0_SENDSTALL);
        return;
    }

    R16(R_TXCSR) = CSR0_SVDOUT;
    for (unsigned i = 0; i < 10000u && (R16(R_TXCSR) & CSR0_OUTPKTRDY); ++i)
        ;
    if (type & 0x80) {
        if (type == 0x80 && req == 6) {                 /* GET_DESCRIPTOR */
            uint8_t dt = (uint8_t)(value >> 8), di = (uint8_t)value;
            if (dt == 1) {
                ep0_reply(dev_desc, sizeof dev_desc, wlength);
                return;
            }
            if (dt == 2) {
                ep0_reply(cfg_desc, sizeof cfg_desc, wlength);
                return;
            }
            if (dt == 3 && di <= 3) {
                uint32_t n = 2;
                ep0_buf[1] = 3;
                if (di == 0) {
                    ep0_buf[2] = 0x09;
                    ep0_buf[3] = 0x04;
                    n = 4;
                } else {
                    for (const char *c = strings[di - 1]; *c && n < 62; ++c) {
                        ep0_buf[n++] = (uint8_t)*c;
                        ep0_buf[n++] = 0;
                    }
                }
                ep0_buf[0] = (uint8_t)n;
                ep0_reply(ep0_buf, n, wlength);
                return;
            }
        } else if (req == 0 && (type & 0x60) == 0) {    /* GET_STATUS */
            ep0_buf[0] = ep0_buf[1] = 0;
            ep0_reply(ep0_buf, 2, wlength);
            return;
        } else if (type == 0x80 && req == 8) {          /* GET_CONFIGURATION */
            ep0_buf[0] = configured;
            ep0_reply(ep0_buf, 1, wlength);
            return;
        } else if (type == 0x81 && req == 10) {         /* GET_INTERFACE */
            ep0_buf[0] = 0;
            ep0_reply(ep0_buf, 1, wlength);
            return;
        } else if (type == 0xa1 && req == 0xfe) {       /* GET_MAX_LUN */
            ep0_buf[0] = 0;
            ep0_reply(ep0_buf, 1, wlength);
            return;
        }
    }
    R16(R_TXCSR) = CSR0_SENDSTALL;                      /* includes device qualifier */
    ep0_state = EP0_IDLE;
}

static void ep0_poll(int irq)
{
    R8(R_INDEX) = 0;
    uint16_t csr = R16(R_TXCSR);
    if (csr & CSR0_SENTSTALL) {
        R16(R_TXCSR) = 0;
        ep0_state = EP0_IDLE;
    }
    if (csr & CSR0_SETUPEND) {
        R16(R_TXCSR) = CSR0_SVDSETUP;
        ep0_state = EP0_IDLE;
    }
    if (ep0_state == EP0_ADDR && irq) {
        /* The SET_ADDRESS status stage has finished: only now switch. */
        R8(R_FADDR) = new_addr;
        ep0_state = EP0_IDLE;
    }
    if (ep0_state == EP0_TX && !(csr & CSR0_INPKTRDY))
        ep0_send_next();
    csr = R16(R_TXCSR);
    if (ep0_state != EP0_TX && (csr & CSR0_OUTPKTRDY)) {
        ep0_state = EP0_IDLE;
        handle_setup();
    }
}

/* ---- bulk endpoints --------------------------------------------------- */
static int bulk_wait_in(void)
{
    R8(R_INDEX) = 1;
    for (uint32_t t = now_us(); now_us() - t < 2000000u;) {
        uint16_t csr = R16(R_TXCSR);
        if (!(csr & (IN_PKTRDY | IN_NOTEMPTY)))
            return 0;
        if (R8(R_INTRUSB) & INTRUSB_RESET) {
            bus_reset = 1;
            return -1;
        }
    }
    return -1;
}

static int bulk_send(const uint8_t *p, uint32_t n)
{
    do {
        if (bulk_wait_in())
            return -1;
        uint32_t k = n < BULK_MPS ? n : BULK_MPS;
        fifo_write(1, p, k);
        R16(R_TXCSR) = IN_MODE | IN_PKTRDY;
        p += k;
        n -= k;
    } while (n);
    return 0;
}

/* One OUT packet into p (room for n bytes); returns its length or -1. */
static int bulk_recv(uint8_t *p, uint32_t n)
{
    R8(R_INDEX) = 1;
    for (uint32_t t = now_us(); now_us() - t < 2000000u;) {
        if (R16(R_RXCSR) & OUT_PKTRDY) {
            uint32_t c = R16(R_RXCOUNT);
            if (c > n) {
                fifo_read(1, p, n);
                uint8_t junk[BULK_MPS];
                fifo_read(1, junk, c - n);
                c = n;
            } else {
                fifo_read(1, p, c);
            }
            R16(R_RXCSR) = 0;
            return (int)c;
        }
    }
    return -1;
}

/* ---- SCSI over bulk-only ---------------------------------------------- */
static uint8_t cbw[31];
static uint32_t sec[128];              /* one sector */
static uint8_t sense_key, sense_asc;
static int ejected;
struct usb_stats usb_stats;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void bot_reset(void)
{
    R8(R_INDEX) = 1;
    R16(R_TXCSR) = IN_MODE | IN_FLUSH | IN_CLEARDT;
    R16(R_RXCSR) = OUT_FLUSH | OUT_CLEARDT;
}

static void send_csw(uint32_t residue, uint8_t status)
{
    uint8_t csw[13] = {'U', 'S', 'B', 'S'};
    memcpy(csw + 4, cbw + 4, 4);
    csw[8] = (uint8_t)residue;
    csw[9] = (uint8_t)(residue >> 8);
    csw[10] = (uint8_t)(residue >> 16);
    csw[11] = (uint8_t)(residue >> 24);
    csw[12] = status;
    bulk_send(csw, 13);
}

/* A data-in reply, cut to what the host asked for; a short reply ends with
 * a short (or zero-length) packet. */
static uint32_t reply_in(const uint8_t *p, uint32_t n, uint32_t want)
{
    if (n > want)
        n = want;
    if (n)
        bulk_send(p, n);
    if (n < want && n % BULK_MPS == 0) {
        bulk_wait_in();
        R16(R_TXCSR) = IN_MODE | IN_PKTRDY;    /* zero-length packet */
    }
    return want - n;
}

static void fail(uint8_t key, uint8_t asc) { sense_key = key; sense_asc = asc; }

static void scsi(void)
{
    uint32_t want = (uint32_t)cbw[8] | cbw[9] << 8 | cbw[10] << 16 | (uint32_t)cbw[11] << 24;
    int in = cbw[12] & 0x80;
    const uint8_t *c = cbw + 15;
    uint8_t r[36];
    uint32_t residue = want;
    uint8_t status = 0;
    memset(r, 0, sizeof r);

    switch (c[0]) {
    case 0x00:                                  /* TEST UNIT READY */
        if (ejected) {
            fail(2, 0x3a);
            status = 1;
        }
        break;
    case 0x03:                                  /* REQUEST SENSE */
        r[0] = 0x70;
        r[2] = sense_key;
        r[7] = 10;
        r[12] = sense_asc;
        residue = reply_in(r, 18, want);
        sense_key = sense_asc = 0;
        break;
    case 0x12:                                  /* INQUIRY */
        r[1] = 0x80;                            /* removable */
        r[2] = 2;
        r[3] = 2;
        r[4] = 31;
        memcpy(r + 8, "YP3     SD card         0.1 ", 28);
        residue = reply_in(r, 36, want);
        break;
    case 0x1a:                                  /* MODE SENSE(6) */
        r[0] = 3;
        residue = reply_in(r, 4, want);
        break;
    case 0x5a:                                  /* MODE SENSE(10) */
        r[1] = 6;
        residue = reply_in(r, 8, want);
        break;
    case 0x1b:                                  /* START STOP UNIT */
        if ((c[4] & 3) == 2)                    /* eject */
            ejected = 1;
        break;
    case 0x1e:                                  /* PREVENT ALLOW MEDIUM REMOVAL */
    case 0x35:                                  /* SYNCHRONIZE CACHE */
    case 0x2f:                                  /* VERIFY(10) */
        break;
    case 0x25:                                  /* READ CAPACITY(10) */
        put_be32(r, sd_card.sectors - 1);
        put_be32(r + 4, 512);
        residue = reply_in(r, 8, want);
        break;
    case 0x23:                                  /* READ FORMAT CAPACITIES */
        r[3] = 8;
        put_be32(r + 4, sd_card.sectors);
        r[8] = 2;
        r[10] = 2;                              /* 512 */
        residue = reply_in(r, 12, want);
        break;
    case 0x28:                                  /* READ(10) */
    case 0x2a: {                                /* WRITE(10) */
        uint32_t lba = be32(c + 2), n = (uint32_t)c[7] << 8 | c[8];
        int write = c[0] == 0x2a;
        if (lba + n > sd_card.sectors || n * 512u != want || !write != !!in) {
            fail(5, 0x21);                      /* LBA out of range */
            status = 1;
            break;
        }
        for (; n; --n, ++lba) {
            if (write) {
                uint8_t *p = (uint8_t *)sec;
                for (uint32_t got = 0; got < 512u;) {
                    int k = bulk_recv(p + got, 512u - got);
                    if (k <= 0)
                        return;                 /* host gone: no CSW */
                    got += (uint32_t)k;
                }
                residue -= 512u;
                if (sd_write(&sd_card, lba, sec)) {
                    fail(3, 0x0c);              /* write error */
                    status = 1;
                }
                ++usb_stats.written;
            } else {
                if (sd_read(&sd_card, lba, sec)) {
                    fail(3, 0x11);              /* unrecovered read error */
                    status = 1;
                    memset(sec, 0, sizeof sec);
                }
                if (bulk_send((const uint8_t *)sec, 512u))
                    return;
                residue -= 512u;
                ++usb_stats.read;
            }
        }
        break;
    }
    default:
        fail(5, 0x20);                          /* invalid command */
        status = 1;
        if (in && want)
            residue = reply_in(r, 0, want);
        break;
    }
    if (status && !in && residue) {
        /* Take and drop data the host still sends. */
        uint8_t junk[BULK_MPS];
        while (residue && bulk_recv(junk, BULK_MPS) > 0)
            residue = residue > BULK_MPS ? residue - BULK_MPS : 0;
    }
    send_csw(residue, status);
}

static void bulk_poll(void)
{
    R8(R_INDEX) = 1;
    if (!(R16(R_RXCSR) & OUT_PKTRDY))
        return;
    uint32_t n = R16(R_RXCOUNT);
    uint8_t buf[64];
    fifo_read(1, buf, n > 64 ? 64 : n);
    R16(R_RXCSR) = 0;
    if (n != 31 || memcmp(buf, "USBC", 4))
        return;                                 /* not a CBW: ignore */
    memcpy(cbw, buf, 31);
    scsi();
}

/* ---- start, poll loop, stop ------------------------------------------- */
/* The ROM's USB board state, as Rockbox usb-board-yp3.c measured it: PMU
 * supply rails 7 and 0xf, clock gate 0x23 and selector 0x12, system bits 0
 * and 6, PHY pads 1.22/1.23 analog, then mode word bit 12 and ~50 ms. Safe
 * to repeat over the ROM's own set-up (same values). */
#define SYS_REG_00   0x40000000u
#define CLK_SEL_12   0x40080084u
#define USB_MODE     0x300u

static void pmu_rmw(uint32_t index, uint32_t keep, uint32_t value)
{
    uint32_t v;
    if (!pmu_read(index, &v))
        pmu_write(index, (v & keep) | value);
    delay_us(50);
}

static void board_prepare(void)
{
    pmu_rmw(0x07, 0xc0, 0x1b);
    pmu_rmw(0x07, 0xc0, 0x1d);
    pmu_rmw(0x07, 0xc0, 0x1e);
    pmu_rmw(0x0f, 0xf8, 0x05);
    gate_on(GATE_USB);
    delay_us(20);
    REG(CLK_SEL_12) |= CLK_SEL_ENABLE;
    REG(SYS_REG_00) |= 1u << 0;
    REG(SYS_REG_00) |= 1u << 6;
    pad_cfg(1, 23, 0xf, 0, 1, 0, 0);            /* analog, dir 1, no pull */
    pad_cfg(1, 22, 0xf, 0, 1, 0, 0);
    R32(USB_MODE) |= 1u << 12;
    delay_us(50000);
}

static void connect(void)
{
    board_prepare();
    R8(R_INTRTXE) = 0;
    R8(R_INTRRXE) = 0;
    R8(R_INTRUSBE) = 0;
    R8(R_POWER) = (uint8_t)(R8(R_POWER) & ~POWER_SOFTCONN);
    delay_us(300000);                           /* long enough for the host to see it go */
    R8(R_FADDR) = 0;
    R8(R_INDEX) = 0;
    R16(R_TXMAXP) = MPS;
    R16(R_RXMAXP) = MPS;
    R16(R_TXCSR) = CSR0_SVDOUT | CSR0_SVDSETUP;
    R8(R_INDEX) = 1;
    R16(R_TXMAXP) = BULK_MPS;
    R16(R_RXMAXP) = BULK_MPS;
    bot_reset();
    (void)R8(R_INTRUSB);
    (void)R16(R_INTRRX);
    (void)R16(R_INTRTX);
    /* Sources enabled (the NVIC line stays off: polled) so status latches. */
    R8(R_INTRTXE) = 1 | 2;
    R8(R_INTRRXE) = 2;
    R8(R_INTRUSBE) = INTRUSB_RESET;
    ep0_state = EP0_IDLE;
    configured = 0;
    ejected = 0;
    sense_key = sense_asc = 0;
    R8(R_POWER) = (uint8_t)(R8(R_POWER) | POWER_SOFTCONN);
}

void usb_disconnect(void)
{
    R8(R_POWER) = (uint8_t)(R8(R_POWER) & ~POWER_SOFTCONN);
}

int usb_msc_run(int (*keep_going)(void))
{
    memset(&usb_stats, 0, sizeof usb_stats);
    connect();
    uint32_t last_check = now_us();
    while (!ejected) {
        uint8_t g = R8(R_INTRUSB);
        uint16_t tx = R16(R_INTRTX);
        (void)R16(R_INTRRX);
        if ((g & INTRUSB_RESET) || bus_reset) {
            bus_reset = 0;
            R8(R_FADDR) = 0;
            ep0_state = EP0_IDLE;
            configured = 0;
            bot_reset();
            ++usb_stats.resets;
        }
        ep0_poll(tx & 1);
        if (configured)
            bulk_poll();
        if (now_us() - last_check > 100000u) {  /* keys and screen, 10 times a second */
            last_check = now_us();
            usb_stats.configured = configured;
            if (!keep_going())
                break;
        }
    }
    usb_disconnect();
    return ejected;
}
