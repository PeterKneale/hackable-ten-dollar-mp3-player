---
title: "14. USB device mode"
parent: "Part 3: The devices"
nav_order: 8
---

# 14. USB device mode: the player as a USB drive

{: .summary }
> How a device introduces itself to a PC over USB, and how a USB stick works: SCSI commands
> wrapped in small packets. Key fact: the PC drives everything; the device only answers, and
> it must answer every request in time and in the exact format.

![USB enumeration, then bulk-only transport: CBW, data, CSW]({{ '/assets/diagrams/usb-bot.png' | relative_url }})

The player's "Connect to PC" menu entry (shown when a cable is in) turns the SD card into a USB
drive. The PC can then copy music straight onto it. The driver is
[`player/usb.c`]({{ site.repo }}/player/usb.c), under 600 lines, polled, with no interrupts.

## Endpoints and transfers

A USB device has **endpoints**, numbered mailboxes. Endpoint 0 is for control: every device has
it, and the PC uses it to ask questions. Other endpoints carry data in one direction each. A
mass-storage device needs two: bulk IN (device to PC) and bulk OUT.

Everything on full-speed USB moves in **packets** of up to 64 bytes. A transfer bigger than a
packet is split, and one shorter than the endpoint's maximum packet size marks the end.

## Enumeration

When the cable goes in (or the device "connects" by switching on its pull-up resistor), the PC:

1. **Resets** the bus. The device goes back to address 0.
2. Asks for the **device descriptor** (18 bytes): USB version, vendor and product ID, and how
   many configurations.
3. Sends **SET_ADDRESS** with a new address.
4. Asks for the **configuration descriptor**: the interfaces and endpoints. Ours says "one
   interface, class 8 (mass storage), subclass 6 (SCSI), protocol `0x50` (bulk-only), two bulk
   endpoints".
5. Asks for **string descriptors**: maker, product and serial number, in UTF-16.
6. Sends **SET_CONFIGURATION**. The device is now ready.

```c
static const uint8_t cfg_desc[32] = {
    9, 2, 32, 0, 1, 1, 0, 0x80, 250,            /* config: bus powered, 500 mA */
    9, 4, 0, 0, 2, 0x08, 0x06, 0x50, 0,         /* interface: mass storage, SCSI, BOT */
    7, 5, 0x81, 0x02, BULK_MPS, 0, 0,           /* EP1 IN, bulk */
    7, 5, 0x01, 0x02, BULK_MPS, 0, 0,           /* EP1 OUT, bulk */
};
```

The vendor and product ID are `1209:0001`, a test ID that [pid.codes](https://pid.codes/) gives
out for private development. A product for sale needs its own.

## The controller: a Mentor MUSB

The SL6801's USB block at `0x40040000` behaves like a Mentor Graphics MUSB core (as the Rockbox
port found). Each endpoint has a control register with bits such as "a packet has arrived"
(`OUTPKTRDY`) and "a packet is ready to send" (`INPKTRDY`), and a FIFO register to read or write
bytes. The boot ROM has already powered and clocked the block when the player starts, so the
driver only resets the controller's state, toggles the connect bit and answers.

## Worked bug: SET_ADDRESS too early

The first version applied the new address as soon as SET_ADDRESS arrived. Enumeration failed.

USB's rule is that the new address takes effect **after the status stage** of the SET_ADDRESS
request: the device must answer that request's final handshake on the old address (0). Switch
early, and the PC's handshake to address 0 goes unanswered. The fix keeps the address pending
and writes it to the address register on the next endpoint 0 event, once the status stage has
finished.

## Worked bug: the 36-byte reply that wrapped

The second version enumerated, but the PC called the device a "Bridge controller" (SCSI device
type 16) instead of a disk. The reply to INQUIRY, the SCSI "who are you" command, is 36 bytes.
The PC was reading the wrong bytes.

{: .measured }
> After the boot ROM, endpoint 1's IN FIFO holds only **32 bytes**. Writing 36 bytes wrapped
> around and overwrote the first four, including the device type. The MUSB FIFO size registers
> (`0x62` to `0x67`) changed nothing.

We could not make the FIFO bigger, so the driver uses 32-byte bulk packets (`BULK_MPS 32`) and
says so in the endpoint descriptors. Full speed allows 8, 16, 32 or 64. Bulk transfers just use
more packets.

## Bulk-only transport

A USB stick speaks SCSI, the command set of old disk drives, wrapped in three kinds of message:

| Message | Size | From | Contents |
|---|---|---|---|
| Command Block Wrapper (CBW) | 31 bytes | PC | Signature `USBC`, a tag, data length and direction, and a SCSI command of up to 16 bytes |
| Data | Any | Either | The data the command moves |
| Command Status Wrapper (CSW) | 13 bytes | Device | Signature `USBS`, the same tag, bytes not moved and a status (0 passed, 1 failed) |

This is the same protocol the boot ROM speaks ([chapter 4](../running/boot-rom.html)). Now we are
on the other side of it.

## SCSI commands a PC really sends

| Command | Opcode | Our answer |
|---|---|---|
| INQUIRY | `0x12` | Direct-access device, removable, vendor and product strings |
| TEST UNIT READY | `0x00` | Ready, unless ejected |
| READ CAPACITY(10) | `0x25` | Last block number and block size (512), from the SD card |
| READ(10) | `0x28` | Read N blocks from the SD card, send them |
| WRITE(10) | `0x2A` | Receive N blocks, write them to the SD card |
| REQUEST SENSE | `0x03` | Why the last command failed |
| MODE SENSE(6) and (10) | `0x1A`, `0x5A` | A minimal page: not write-protected |
| START STOP UNIT | `0x1B` | Eject: leave USB mode |
| PREVENT ALLOW MEDIUM REMOVAL, SYNCHRONIZE CACHE, VERIFY | | Accept, do nothing |
| Anything else | | Fail with sense "invalid command" |

A failed command returns status 1 in the CSW. The PC then sends REQUEST SENSE to ask why, and the
reply carries a sense key and code: `5/0x20` invalid command, `5/0x21` block out of range, `3/0x11`
read error, `3/0x0C` write error. Getting these right matters, because a PC that gets a confusing
answer retries, resets the device or gives up.

## Leaving

USB mode ends when the PC ejects the drive (START STOP UNIT), when Left is pressed or when the
cable comes out. The player then mounts the card again (its caches are now wrong,
[chapter 11](fat32.html)) and shows the root folder.

{: .measured }
> Reads run at about 0.85 MB/s and writes at about 200 KB/s. Full-speed USB tops out near
> 1 MB/s for bulk transfers in practice; the write speed is limited by single-block SD writes.
> 256 KB written from the PC read back identical after reconnecting.

{: .exercise }
> 1. Plug the player in with "Connect to PC" and watch `sudo dmesg -w`. Match each line to a
>    step of enumeration or a SCSI command.
> 2. Add a second logical unit that shows a read-only 1 MB RAM disk. Which descriptors and
>    commands change? (Hint: GET_MAX_LUN.)
> 3. Use multi-block SD writes (`CMD25`) for WRITE(10). Measure the speed-up.
