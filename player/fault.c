/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fault handler. Once the player runs, USB is gone, so a crash is shown on
 * the panel: the fault status registers and where it happened. Look up PC
 * and LR in build/player.elf (llvm-objdump -d, or addr2line). */
#include "app.h"
#include "hw.h"
#include "fmt.h"
#include "lcd.h"

#define SCB_CFSR 0xe000ed28u        /* configurable fault status */
#define SCB_HFSR 0xe000ed2cu        /* hard fault status */
#define SCB_BFAR 0xe000ed38u        /* bus fault address */
#define RED   RGB565(255, 0, 0)
#define WHITE RGB565(255, 255, 255)

/* frame: the exception stack frame (r0-r3, r12, lr, pc, xpsr). */
void fault_report(uint32_t *frame)
{
    static const char *const names[] = {"CFSR", "HFSR", "PC", "LR", "BFAR"};
    uint32_t vals[5] = {REG(SCB_CFSR), REG(SCB_HFSR), frame[6], frame[5], REG(SCB_BFAR)};
    char hex[9];
    lcd_err = 0;                    /* try the panel even after an LCD error */
    fill(0, 0, W, H, RED);
    text(4, 4, "FAULT", 2, WHITE, RED);
    for (uint32_t i = 0; i < 5; ++i) {
        put_hex(hex, vals[i]);
        text(4, 30 + 12 * i, names[i], 1, WHITE, RED);
        text(40, 30 + 12 * i, hex, 1, WHITE, RED);
    }
    for (;;)
        ;
}

/* Pass the stack the fault was taken on (bit 2 of EXC_RETURN). */
__attribute__((naked)) static void fault_entry(void)
{
    __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n b fault_report");
}

/* Hard, memory management, bus and usage faults. */
void fault_install(void (**vectors)(void))
{
    for (int i = 3; i <= 6; ++i)
        vectors[i] = fault_entry;
}
