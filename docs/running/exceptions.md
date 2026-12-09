---
title: "6. Exceptions and interrupts"
parent: "Part 2: Getting code running"
nav_order: 3
---

# 6. Exceptions and interrupts

{: .summary }
> How a Cortex-M finds interrupt handlers, why the player has to fake a return from the ROM's
> interrupt to take the machine over, and how to see a crash with no debugger. Key fact: code
> started from an interrupt handler cannot be interrupted by lower-priority interrupts, so the
> player "returns" into its own code in thread mode.

## Vector tables

A Cortex-M has no fixed interrupt handler addresses. It has a **vector table**: word 0 is the
initial stack pointer, word 1 the reset handler, words 2 to 15 the system exceptions (NMI, hard
fault, memory fault, bus fault, usage fault, SVC, SysTick and so on) and word 16 onwards one
entry per peripheral interrupt. The register `VTOR` (`0xE000ED08`) says where the table is.

When an interrupt fires, the hardware pushes eight registers (`r0` to `r3`, `r12`, `lr`, `pc`,
`xPSR`) onto the stack, loads the handler's address from the table and runs it. `lr` holds a
magic value starting `0xFFFFFFF`. Branching to that value tells the hardware to unstack the eight
registers and resume where it left off. That is why a handler can be a normal C function.

## Thread mode and handler mode

The CPU runs either in **thread mode** (normal code) or **handler mode** (inside an exception).
An exception can only preempt code of lower priority. Code running in thread mode can be
interrupted by anything enabled. Code running inside a handler can be interrupted only by
higher-priority exceptions.

## The problem: we start inside the ROM's USB interrupt

[Chapter 4](boot-rom.html) showed that the ROM calls our code from its USB interrupt handler.
For the small examples that is fine: they run, reply and return. The player never returns, and
it needs the audio DMA interrupt to fire. Started from the ROM's handler, it would sit in handler
mode at the USB interrupt's priority, and the audio interrupt might never be taken.

## The fix: return from an exception we never entered

The player's entry ([`player/start.S`]({{ site.repo }}/player/start.S)) builds a fake exception
frame on its own stack and executes an exception return, as if the ROM's interrupt had finished:

```armasm
    ldr r0, =__stack_top
    mrs r1, ipsr              @ IPSR != 0: we are in a handler
    cbz r1, 1f
    ldr r2, =0xE000ED14       @ CCR.NONBASETHRDENA: allow thread mode while
    ldr r3, [r2]              @ an exception is still marked active
    orr r3, r3, #1
    str r3, [r2]
    sub r0, r0, #32           @ an 8-word frame: r0-r3, r12, lr, pc, xPSR
    ...                       @ zero r0-r3, r12, lr
    ldr r1, =run_thread
    bic r1, r1, #1
    str r1, [r0, #24]         @ "return" address = our code
    mov r1, #0x01000000       @ xPSR with only the Thumb bit
    str r1, [r0, #28]
    msr msp, r0
    ldr lr, =0xFFFFFFF9       @ EXC_RETURN: thread mode, main stack
    bx lr                     @ unstack the frame and land in run_thread
```

The hardware pops the frame and continues at `run_thread`, in thread mode, on our stack. The
ROM's USB interrupt is still marked active in the interrupt controller, which is why
`NONBASETHRDENA` has to be set first: without it, returning to thread mode with an active
exception is a usage fault. The ROM never gets control back, and its USB device disappears
from the host.

## Our own vector table

`run_main()` in [`player/main.c`]({{ site.repo }}/player/main.c) then installs a table in RAM:

```c
static void (*vectors[128])(void) __attribute__((aligned(512)));

for (int i = 0; i < 128; ++i)
    vectors[i] = ignore_irq;
fault_install(vectors);                         /* entries 3 to 6 */
vectors[16 + AUDIO_IRQ] = audio_dma_irq;        /* IRQ 62 */
for (int i = 0; i < 8; ++i) {
    REG(NVIC_ICER(i)) = 0xffffffffu;            /* every interrupt off */
    REG(NVIC_ICPR(i)) = 0xffffffffu;            /* and not pending */
}
REG(SYST_CSR) = 0;                              /* SysTick off */
REG(SCB_SHCSR) |= 7u << 16;                     /* separate usage, bus, mem faults */
REG(SCB_VTOR) = (uint32_t)(uintptr_t)vectors;
__asm volatile("dsb\n isb\n cpsie i");
```

The table must be aligned to its size rounded up to a power of two: 128 entries of 4 bytes is
512 bytes. Every interrupt the ROM had enabled is switched off first, so none of them jumps into
the ROM's handlers. Only the audio DMA interrupt is switched on later, by the audio driver.

## The FPU must be switched on

The player uses floating point (minimp3 and a test tone). The Cortex-M4F's FPU is off after
reset, and the first float instruction faults until `CPACR` (`0xE000ED88`) grants access to
coprocessors 10 and 11. The entry code does that before anything else. It also clears a pending
"lazy" FPU state flag (`FPCCR`), in case the ROM's interrupt had used the FPU.

## A fault screen instead of a debugger

When code dereferences a bad pointer, the CPU raises a fault. Without a handler it locks up and
the screen freezes. [`player/fault.c`]({{ site.repo }}/player/fault.c) installs one that paints
the screen red and shows:

| Value | Where it comes from | What it tells you |
|---|---|---|
| CFSR | `0xE000ED28` | Kind of fault (bad address, undefined instruction, unaligned, divide by zero) |
| HFSR | `0xE000ED2C` | Whether a fault escalated to a hard fault |
| PC | Stacked frame, word 6 | The instruction that faulted |
| LR | Stacked frame, word 5 | Where the faulting function was called from |
| BFAR | `0xE000ED38` | The bad address, for a precise bus fault |

```c
__attribute__((naked)) static void fault_entry(void)
{
    __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n b fault_report");
}
```

Bit 2 of `lr` (`EXC_RETURN`) says which stack the frame went on. The handler passes that stack
to `fault_report()`, which reads the stacked `pc`. Look the address up in the ELF:

```sh
llvm-addr2line -e build/player.elf 0x8412a6
```

During development this caught a stack overflow (image and buffers had grown into the stack).
The linker script now refuses to link when that happens:

```ld
ASSERT(__bss_end <= __stack_limit, "player image and bss overlap the stack")
```

{: .exercise }
> 1. Add `*(volatile int *)0 = 1;` to the player's start-up and run it. Decode CFSR and BFAR with
>    the Arm v7-M Architecture Reference Manual.
> 2. Remove the `NONBASETHRDENA` write. What do you expect to happen, and what does?
> 3. The table could be a `const` array filled in by the compiler. What would that need, and
>    what would you lose?
