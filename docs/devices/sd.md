---
title: "10. The SD card"
parent: "Part 3: The devices"
nav_order: 4
---

# 10. Storage, part 1: the SD card

{: .summary }
> How an SD card is woken up, identified and read one 512-byte block at a time, with DMA doing
> the copying. Key fact: an SD card is a small computer that speaks a command protocol; you send
> numbered commands and it answers with status words.

![SD commands and the DMA descriptor that moves a 512-byte block]({{ '/assets/diagrams/sd-dma.png' | relative_url }})

## Commands and responses

An SD card has a controller inside. The host sends **commands**: a 6-bit index (`CMD0` to
`CMD63`) and a 32-bit argument. The card replies with a **response**, usually 48 bits holding a
status word, sometimes 136 bits for identity data. "Application" commands (`ACMDn`) are two
commands: `CMD55` first, meaning "the next one is an application command".

Data blocks travel on separate data lines (four of them in 4-bit mode), framed with CRCs. The
SoC's SD host controller handles the electrical side, the CRCs and the framing. Software decides
which commands to send and what to do with the answers.

## Waking a card up

Every SD card starts in "identification mode" with a slow clock (under 400 kHz). The sequence in
`sd_init()` ([`lib/sd.c`]({{ site.repo }}/lib/sd.c)) is the standard one:

| Step | Command | Why |
|---|---|---|
| 1 | `CMD0` | Go idle. Resets the card's state machine. |
| 2 | `CMD8`, argument `0x1AA` | "Can you run at 2.7 to 3.6 V?" A v2 card echoes `0x1AA`. Old v1 cards do not answer, and we do not support them. |
| 3 | `ACMD41` in a loop | "Start up, and I can handle high capacity." Repeat until the ready bit is set (it takes up to a second). The response's CCS bit says whether the card is high capacity (SDHC/SDXC). |
| 4 | `CMD2` | Send your identity (CID: maker, serial number). |
| 5 | `CMD3` | Pick an address (RCA) for yourself. Later commands use it. |
| 6 | `CMD9` | Send your CSD: block size and capacity. |
| 7 | `CMD7` | Select: the card enters "transfer" state. |
| 8 | `ACMD6`, argument 2 | Use 4 data lines. |
| 9 | `CMD13` | Status. Must say "ready" and "transfer state". |

Then the host switches to the fast data clock (divider 64 down to 1).

High-capacity cards are addressed by block number; old standard-capacity cards by byte offset.
The driver remembers which (`sector_addressed`) and shifts by 9 when needed.

## The controller's command words

The SL6801's SD host takes a packed 16-bit word per command, which tells the controller the
index, the response type and whether data follows. The values come from the stock firmware via
the Rockbox port:

```c
#define CMD0   0xa400u
#define CMD8   0x2548u
#define CMD17  0x2351u      /* read one block */
#define CMD24  0x2758u      /* write one block */
#define ACMD41 0x2569u
```

The low six bits are the command index (`0x11` = 17, `0x18` = 24). The other bits appear to select the response length and whether data follows. We know the
values work, not every
bit's name. This is typical of undocumented hardware: you can use a value long before you fully
understand it.

## Reading a block with DMA

Copying 512 bytes from the controller's FIFO by hand would work, but this controller has a
**descriptor DMA**: you give it a small table in RAM saying where the data goes, and it moves the
data itself.

```c
static uint32_t dma_desc[4] __attribute__((aligned(16)));

dma_desc[0] = 0x10u;                        /* control flags */
dma_desc[1] = 512;                          /* bytes */
dma_desc[2] = (uint32_t)(uintptr_t)buf;     /* where to */
dma_desc[3] = (uint32_t)(uintptr_t)dma_desc;/* next descriptor: itself, one block only */
REG(SD_DMA_DESC) = (uint32_t)(uintptr_t)dma_desc;
...
command(CMD17, 17, card->sector_addressed ? lba : lba << 9, &r);
dma_desc[0] |= 0x80000000u;                 /* hand it to the DMA ("owned") */
__asm volatile("dsb" ::: "memory");
REG(SD_DMA_START) = 1u;
```

Then the driver polls until both the controller says "data done" and the DMA says "receive
done". Both, because either one alone can come first.

Two details matter:

- **The `dsb` barrier.** The descriptor is in normal memory and the DMA reads it directly. The
  barrier makes sure the CPU's write of the owner bit has actually reached memory before the DMA
  is started.
- **Alignment.** The buffer must be 4-byte aligned. `sd_read()` refuses one that is not, instead
  of corrupting data silently.

## Writing

`CMD24` does the same in the other direction. After the data, the card is busy programming its
flash for a few milliseconds. The driver sends `CMD13` every 100 µs until the card says it is
back in transfer state, for up to a second. Skipping that wait works most of the time and
corrupts data the rest.

{: .measured }
> With our 256 GB SDXC card, writes through the USB drive mode
> ([chapter 14](usb.html)) run at about 200 KB/s, limited by one-block writes. Multi-block
> writes (`CMD25`) would be the next speed-up.

## Timeouts by time, not by count

The Rockbox driver bounds its waits by counting register reads. In recovery mode the CPU runs at
a different speed from the speed that driver assumed, so the counts were wrong. Our cold-start
waits are bounded by the microsecond counter instead ([chapter 9](time.html)). If a step fails,
`sd_init()` returns which step, and `./yp3 sd` prints it.

{: .exercise }
> 1. `sd_init()` keeps the card's CSD in `card->csd`. Decode its fields (read speed, block size,
>    capacity) with the SD Physical Layer Simplified Specification. Then add `CMD10` to read the
>    CID: maker, product name and date.
> 2. Chain two descriptors to read two blocks with one `CMD18` (multi-block read). What else
>    must change?
> 3. Time 1,000 single-block reads with `now_us()`. What is the throughput, and where does the
>    time go?
