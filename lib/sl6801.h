/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6801 register addresses shared by every program in this repo.
 *
 * There is no public datasheet. Addresses and names follow the Rockbox YP3
 * port (firmware/export/sl6801.h), which worked them out on hardware; each
 * driver keeps its own block's registers next to its code. Only what more
 * than one driver needs lives here.
 */
#ifndef YP3_SL6801_H
#define YP3_SL6801_H
#include <stdint.h>

/* 32-bit memory-mapped register access. */
#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))

/* Free-running 1 MHz counter (32 bits, wraps every 71.6 minutes). */
#define COUNTER_LO      0x40082104u

/* Clock control. CLK_ROOT read 0x70 in ROM USB mode on our unit. */
#define CLK_ROOT        0x40080030u
#define CLK_GATE_ACK(id) (0x40080060u + 4u * ((id) / 32u))
#define CLK_GATE_REQ(id) (0x40080070u + 4u * ((id) / 32u))
#define CLK_SEL_ENABLE  (1u << 0)       /* bit 0 of every CLK_SEL_xx selector */

/* Clock gate IDs (bit number across the REQ/ACK words). */
#define GATE_USB        0x23u
#define GATE_SD         0x24u
#define GATE_PWM        0x44u
#define GATE_ADC        0x54u
#define GATE_LCD        0x5cu

/* GPIO / pad control: 0x40 bytes per bank. Field layout in hw.c pad_cfg(). */
#define GPIO_BANK(b)    (0x40081000u + 0x40u * (b))
#define GPIO_INPUT(b)   (GPIO_BANK(b) + 0x10u)  /* pin levels, read only */
#define GPIO_SET(b)     (GPIO_BANK(b) + 0x34u)  /* write 1: output latch high */
#define GPIO_CLEAR(b)   (GPIO_BANK(b) + 0x38u)  /* write 1: output latch low */
#define GPIO_PIN_ENABLE 0x40081404u

/* Pad multiplexer codes (4 bits per pin). */
enum { MUX_GPIO = 0x0, MUX_1 = 0x1, MUX_ALT5 = 0x5, MUX_SD = 0xb, MUX_LCD = 0xc,
       MUX_ANALOG = 0xf };

/* PMU bridge: an 8-bit register file in the power chip, one transfer at a
 * time (hw.c pmu_read/pmu_write). */
#define PMU_CMD         0x40085104u
#define PMU_WDATA       0x40085108u
#define PMU_RDATA       0x4008510cu
#define PMU_STATUS      0x40085110u
#define PMU_CMD_WRITE   0x40000060u     /* | index << 8 */
#define PMU_CMD_READ    0x40000061u
#define PMU_START       0x80000000u     /* set to start; reads back set while busy */
#define PMU_STATUS_ERROR 0xf000u

/* PMU registers used by more than one program. */
#define PMU_REG_POWER_STATUS 0x2au      /* bit 1 Centre key down, bit 2 USB power */
#define PMU2A_KEY_DOWN   0x02u
#define PMU2A_EXT_POWER  0x04u

#endif
