---
title: "4. Talking to the boot ROM"
parent: "Part 2: Getting code running"
nav_order: 1
---

# 4. Talking to the boot ROM

{: .summary }
> How the PC puts code into the player's RAM and runs it, using only the boot ROM. Key fact:
> the ROM pretends to be a USB memory stick, and two vendor SCSI commands ("write RAM" and
> "call RAM") are all a loader needs.

![Boot flow: the ROM checks Down, then either USB recovery or the stock bootloader]({{ '/assets/diagrams/boot-flow.gif' | relative_url }})

## The ROM is a USB mass-storage device

When Down is held at reset, the boot ROM brings up the USB controller and enumerates as
`301a:2800`, a USB mass-storage device using the bulk-only transport. That is the same protocol
every USB stick speaks: the host sends a 31-byte **command block wrapper** (CBW) holding a SCSI
command, then optional data, then the device sends a 13-byte **command status wrapper** (CSW).

Normal SCSI commands such as READ(10) do nothing useful here. The ROM adds a vendor command,
opcode `0xC0`, whose 16-byte command block is:

| Bytes | Field | Meaning |
|---|---|---|
| 0 | `0xC0` | Vendor opcode |
| 1 | `cmd` | 9 = write RAM, 10 = call RAM |
| 2-5 | `len`, little-endian | Write: byte count |
| 6-9 | `addr`, little-endian | Write: destination. Call: entry address |

The [smartlink_flash](https://github.com/ilyakurdyukov/smartlink_flash) project worked this out
and used it to dump flash. We use the same two commands, with our own code.

## Writing and calling RAM

In [`yp3.py`]({{ site.repo }}/yp3.py), a command is one CBW, then data, then the CSW:

```python
def _cmd(self, cmd, arg_len, arg_addr, data_len, recv, out=b""):
    cdb = struct.pack("<BBII", 0xC0, cmd, arg_len, arg_addr).ljust(16, b"\0")
    cbw = struct.pack("<IIIBBB", CBW_SIG, self.tag, data_len,
                      0x80 if recv else 0, 0, 16) + cdb
    self.ep_out.write(cbw)
    ...
```

`write_ram(addr, data)` sends command 9 in 1 KiB pieces. `exec_ret(entry)` sends command 10 with
the entry address. The low bit of the address is set (`entry | 1`) because Cortex-M only runs
Thumb code, and a branch to an even address faults.

## What the called code gets

The ROM calls our code like a C function, from inside its USB interrupt handler:

- `r4` holds the address of the ROM's USB state, `0x800DE8` on this chip. We call it `desc`.
- A reply goes in the 64 bytes at `desc + 8`, with its length as a 16-bit value at `desc + 6`.
  The ROM sends it to the host as the command's data.
- The code must **return**. The ROM is in the middle of handling a USB transfer, and the host is
  waiting for the CSW.

So a program for the ROM looks like this ([`examples/hello/start.S`]({{ site.repo }}/examples/hello/start.S)):

```armasm
_start:
    push {r4-r11, lr}       @ the ROM expects its registers back
    mov r5, sp              @ keep the ROM's stack pointer
    ldr r0, =__stack_top    @ use our own stack
    mov sp, r0
    ...                     @ zero .bss
    mov r0, r4              @ hello_main(desc)
    bl hello_main
    mov sp, r5
    movs r1, #64            @ reply length
    strh r1, [r4, #6]
    pop {r4-r11, pc}        @ back to the ROM
```

## Where code can go

The ROM uses parts of RAM for itself while in recovery mode: `0x800000` to `0x806000` and
`0x830000` to `0x83C000`. The 8 KiB at `0x806000` to `0x808000` is free, which is where the small
programs load: code from the bottom, a 1 KiB stack at the top. The MP3 player is too big for
that window and loads at `0x840000` instead ([chapter 5](hello.html) has the full map).

## Reading memory back

The ROM has no "read RAM" command, but "call RAM" can return 64 bytes. So reading is done with a
tiny program that copies memory into the reply buffer. The host passes the source address in
the command's `len` field, which command 10 otherwise ignores. Our version is 30 bytes of
assembly ([`tools/romread.S`]({{ site.repo }}/tools/romread.S)):

```armasm
romread:
    ldr.w   r2, [r4, #0x210]        @ length the host asked for (cbw.data_len)
    ldr.w   r1, [r4, #0x219]        @ source address (the CDB's len field)
    strh    r2, [r4, #6]            @ reply length
    add.w   r0, r4, #8              @ reply buffer
1:  cbz     r2, 2f
    ldrb    r3, [r1], #1
    strb    r3, [r0], #1
    subs    r2, #1
    b       1b
2:  bx      lr
```

`desc + 0x210` and `desc + 0x219` are where the ROM keeps the CBW it just received. They are
facts about this ROM found by others, and the reason the code is tested in an emulator
([`tests/test_romread.py`]({{ site.repo }}/tests/test_romread.py)) before it goes near the
device.

## Programs that do not return

The MP3 player has to take the machine over: it needs interrupts, its own vector table and no
time limit. It is still started by command 10, so it starts inside the ROM's interrupt handler.
[Chapter 6](exceptions.html) shows how it leaves handler mode for good. The host sends that
command without waiting for a reply, and the ROM's USB device disappears.

## Flash access

The ROM also has flash commands, but in recovery mode they hang: the SPI flash controller is not
clocked. Instead, a separate program, `svc` (from the
[auto-rockbox](https://github.com/jaydens-tasty-slop/auto-rockbox) project, copied unchanged),
loads into the free window and does flash reads, CRCs and sector writes. The host tool's
`backup`, `flash` and `patch` commands use it.

{: .exercise }
> 1. `./yp3 info` shows VTOR, the vector table address. Read its first two words with
>    `./yp3 read32 0x800000 0x800004`. Which one
>    is the initial stack pointer and which is the reset address?
> 2. Change [`tools/romread.S`]({{ site.repo }}/tools/romread.S) to copy words instead of bytes
>    when the length is a multiple of 4. Run `make test` to check it in the emulator. Why does
>    the unaligned source address matter?
> 3. What happens if a program forgets to set the reply length? Try it with hello world.
