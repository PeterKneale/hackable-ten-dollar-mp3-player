---
title: "5. Hello, bare metal"
parent: "Part 2: Getting code running"
nav_order: 2
---

# 5. Hello, bare metal

{: .summary }
> What a C program needs before `main()` when there is no operating system: a stack, zeroed
> globals, a linker script that puts everything at the right address and a flat binary. Key
> fact: hello world is 2.6 KB and runs in 236 ms, most of it waiting for the LCD to reset.

![Memory map: SRAM regions used by the ROM, our programs and the player]({{ '/assets/diagrams/memory-map.png' | relative_url }})

## No OS means no start-up code

On a PC, `main()` runs after the C library has set up a stack, zeroed uninitialised globals,
copied initialised ones and opened standard output. On bare metal, nobody has done any of that.
The ROM jumps to an address and that is all.

Our start-up code ([`examples/hello/start.S`]({{ site.repo }}/examples/hello/start.S), shown in
[chapter 4](boot-rom.html)) does the minimum:

1. Save the ROM's registers and stack pointer.
2. Point `sp` at our own stack.
3. Zero `.bss`, the section the compiler uses for globals that start at zero.
4. Call the C function.
5. Restore and return.

It skips copying `.data` (initialised globals) because the whole program, `.data` included, is
loaded straight into RAM by the host. A program that runs from flash would have to copy it.

## The linker script decides every address

C code does not know where it will run; the linker does. [`lib/ram.ld`]({{ site.repo }}/lib/ram.ld)
is nine lines:

```ld
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x806000, LENGTH = 0x1c00 }
SECTIONS {
    .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > RAM
    .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; } > RAM
    __stack_top = 0x808000;
    /DISCARD/ : { *(.ARM.*) *(.comment) }
}
```

- `ORIGIN = 0x806000`: the free window the ROM leaves. `LENGTH = 0x1c00` stops 1 KiB short of its
  end, which is the stack. If the program grows too big, the link fails instead of the stack
  silently overwriting code.
- `KEEP(*(.entry))` first: the start-up code goes at exactly `0x806000`, the address the host
  calls.
- `__bss_start`, `__bss_end` and `__stack_top` are symbols the start-up code uses.

## Building

```sh
clang --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -Os -ffreestanding -nostdlib -c hello.c
ld.lld -T lib/ram.ld --gc-sections start.o hello.o lcd.o hw.o -o hello.elf
python3 tools/elf2bin.py hello.elf hello.bin
```

`-ffreestanding` tells the compiler there is no C library, so it does not assume `printf` or
`memcpy` exist. `--gc-sections` with `-ffunction-sections` drops functions nobody calls. The
[`Makefile`]({{ site.repo }}/Makefile) does all of this for every program.

The ELF file holds sections, symbols and debug information. The ROM wants raw bytes to copy to
an address, so [`tools/elf2bin.py`]({{ site.repo }}/tools/elf2bin.py) flattens the allocated
sections into one image. It copies sections, not segments, because `ld.lld` puts the ELF headers
in the first segment and they would end up in RAM.

{: .measured }
> `build/hello.bin` is 2,624 bytes. `./yp3 run build/hello.bin` returns in about a quarter of a
> second; the program reports 236 ms, nearly all of it the LCD's reset and sleep-out delays.

## The program

[`examples/hello/hello.c`]({{ site.repo }}/examples/hello/hello.c), minus the reply:

```c
void hello_main(uint32_t desc)
{
    const uint16_t navy = 0x0010, white = 0xffff, yellow = 0xffe0, cyan = 0x07ff;
    lcd_init();
    fill(0, 0, W, H, navy);
    text((W - text_width("Hello,", 3)) / 2, 40, "Hello,", 3, white, navy);
    text((W - text_width("world!", 3)) / 2, 72, "world!", 3, yellow, navy);
    text((W - text_width("from the YP3", 1)) / 2, 120, "from the YP3", 1, cyan, navy);
    backlight(60);
}
```

The LCD driver is the subject of [chapter 7](../devices/lcd.html). Here it is enough that
`lcd_init()` brings the panel up and `fill` and `text` draw.

## Debugging without a debugger

There is no serial port and no debug probe on the player. The reply buffer is the debugger:
hello world puts a step code, a register value and its run time in the 64-byte reply, and the
host prints them. When the screen stayed dark during bring-up, the step code said which wait had
timed out. Every program in `examples/` does the same.

## Shared code: `lib/`

Every program needs the same few helpers: read the microsecond counter, set a pad's function,
turn on a clock gate, talk to the power chip. They live in [`lib/hw.c`]({{ site.repo }}/lib/hw.c),
and every register address lives in [`lib/sl6801.h`]({{ site.repo }}/lib/sl6801.h). The drivers
(`lcd.c`, `keys.c`, `sd.c`) build on those. Each program compiles its own copy of `lib/` with its
own compiler flags.

{: .exercise }
> 1. Delete `KEEP(*(.entry))` from the linker script and look at the start of
>    `llvm-objdump -d build/hello/examples/hello/start.S.o`. Where would execution start now?
> 2. Make a global `int counter = 5;`, print it in the reply and run the program twice. Then
>    make it `int counter;` and increment it each run. Explain both results.
> 3. Shrink `LENGTH` in `ram.ld` until the link fails. How much room is left?
