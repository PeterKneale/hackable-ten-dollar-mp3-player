---
title: Glossary
parent: Appendices
nav_order: 3
---

# Glossary

ADC
: Analogue-to-digital converter. Turns a voltage into a number (12 bits here).

Bare metal
: Code that runs with no operating system underneath.

BOT
: Bulk-only transport. The USB mass-storage protocol: CBW, data, CSW.

BPB
: BIOS parameter block. The FAT boot sector's description of the file system's layout.

CBW, CSW
: Command block wrapper (31 bytes, PC to device) and command status wrapper (13 bytes, back).

Clock gate
: A switch that feeds a hardware block its clock. A block with its gate off ignores its registers.

Cluster
: FAT's unit of allocation: a fixed number of 512-byte blocks.

Codec
: Here, the chip's audio converter: digital samples in, analogue voltages out.

DMA
: Direct memory access. Hardware that copies data between memory and a device without the CPU.

Endpoint
: A numbered USB mailbox in one direction. Endpoint 0 is for control.

Enumeration
: The PC asking a newly attached USB device what it is and giving it an address.

Frame (audio)
: One sample for every channel at one instant: 4 bytes for 16-bit stereo.

Frame (MP3)
: One compressed unit of an MP3 file, 1,152 samples per channel for MPEG-1 Layer III.

Handler mode, thread mode
: The Cortex-M's two modes: inside an exception, and normal code.

ID3
: The tag format for MP3 metadata: title, artist, cover.

MCU (JPEG)
: Minimum coded unit. The block of pixels a JPEG is decoded in, 8x8 or 16x16.

Mux
: The pad multiplexer: chooses which hardware block drives a pin.

PLL
: Phase-locked loop. Makes a precise clock (here, for 44.1 kHz audio) from another one.

PMU
: Power-management unit. A separate chip for power, charging, the power key and the battery.

Pull-up, pull-down
: A weak resistor inside the chip that holds an undriven pin high or low.

Q15
: A fixed-point number format: a 16-bit integer standing for value / 32768.

RGB565
: 16-bit colour: 5 bits red, 6 green, 5 blue.

Ring buffer
: A fixed array used as a queue, with read and write positions that wrap around.

SCSI
: The disk command set USB sticks use inside BOT (READ(10), WRITE(10), INQUIRY...).

VTOR
: Vector table offset register: where the CPU looks for exception handlers.

XIP
: Execute in place: running code straight from memory-mapped flash.
