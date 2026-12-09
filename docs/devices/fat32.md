---
title: "11. FAT32"
parent: "Part 3: The devices"
nav_order: 5
---

# 11. Storage, part 2: FAT32

{: .summary }
> How a file system turns a card full of numbered 512-byte blocks into folders and files. Key
> fact: FAT32 is a linked list. Each cluster's entry in the File Allocation Table says which
> cluster comes next.

![FAT32 layout and a cluster chain walk]({{ '/assets/diagrams/fat32-layout.gif' | relative_url }})

The SD driver from [chapter 10](sd.html) reads block number N. Everything else, from "where is
`Music/song.mp3`" to "give me its next 16 KiB", is the file system. Ours is read-only FAT32 in
about 230 lines ([`player/fat.c`]({{ site.repo }}/player/fat.c)), written from Microsoft's FAT
specification.

## The layout

| Region | Where | Contents |
|---|---|---|
| MBR | Block 0 | Partition table: four 16-byte entries. Type `0x0B` or `0x0C` is FAT32. |
| Boot sector | First block of the partition | The BIOS parameter block (BPB): block size, blocks per cluster, reserved blocks, FAT size, root folder's cluster |
| Reserved | After the boot sector | FSInfo, a backup boot sector |
| FAT 1, FAT 2 | After the reserved blocks | One 32-bit entry per cluster (two copies) |
| Data | The rest | Clusters, numbered from 2 |

`fat_mount()` reads block 0. If it is already a FAT32 boot sector (some cards have no partition
table), it uses it; otherwise it finds the first FAT32 partition. From the BPB it computes where
the FAT and the data area start:

```c
spc = b[13];                                  /* sectors per cluster */
fat_lba = part_lba + le16(b + 14);            /* after the reserved sectors */
data_lba = fat_lba + b[16] * le32(b + 36);    /* after all FAT copies */
root_clus = le32(b + 44);
```

A **cluster** is the unit of allocation: several blocks (64 on our 256 GB card, so 32 KiB).
Cluster N starts at block `data_lba + (N - 2) * spc`.

## Files are chains of clusters

A folder entry gives a file's first cluster and its size. To find the second cluster, read the
first cluster's entry in the FAT:

```c
static uint32_t next_cluster(uint32_t c)
{
    uint32_t lba = fat_lba + c / 128u;        /* 128 four-byte entries per block */
    if (lba != fat_buf_lba) {                 /* one-block cache */
        if (sd_read(&sd_card, lba, fat_buf))
            return 0x0fffffffu;
        fat_buf_lba = lba;
    }
    return fat_buf[c % 128u] & 0x0fffffffu;   /* top 4 bits are reserved */
}
```

A value of `0x0FFFFFF8` or more means end of chain. Reading a file is: read the cluster's blocks,
follow the chain, repeat, stop at the file's size.

## Folders are files of 32-byte entries

A folder is a chain of clusters too, holding 32-byte entries: an 8.3 name, attribute bits,
first cluster and size. A first byte of `0x00` ends the folder; `0xE5` marks a deleted entry.

Long names were added later without breaking old systems. A long name is stored as extra entries
just before the 8.3 entry, each holding 13 UTF-16 characters, with the attribute value `0x0F`
that old systems skip. The pieces are numbered and stored in reverse order; the last one has
bit 6 set. Our listing collects them, then attaches the name to the next normal entry. Characters
outside ASCII show as `?`, because the font has only ASCII.

`fat_list()` also skips hidden macOS `._` files, filters by extension (`.mp3`) and keeps the
result sorted, folders first, with an insertion sort as entries arrive.

## Reading fast enough for audio

MP3 at 320 kbit/s needs 40 KB/s, which is easy, but the reads come in 16 KiB requests. `fat_read()`
takes a shortcut: when a whole aligned block is wanted, it reads straight into the caller's
buffer instead of through the one-block cache. `fat_seek()` walks the chain from the start for a
backward seek and from the current cluster for a forward one.

## Caches and a card that changes under you

The driver caches one data block and one FAT block. That was a bug once the player gained a
USB drive mode ([chapter 14](usb.html)): the PC rewrote the card, the player remounted it, and a
stale cached block made a new folder look empty. `fat_mount()` now drops both caches.

The general lesson: a cache needs a rule for when it is wrong, and "the medium was replaced"
must be one.

## The 37-second wait

{: .measured }
> With the player as a USB drive, Linux's file manager hung for 37 seconds after connecting a
> 256 GB card. During that time, the player's "read" counter climbed steadily.

FAT32 does not store free space reliably (FSInfo holds a hint that may be stale), so Linux
counts free clusters by reading the whole FAT on the first `statfs()`. On a 256 GB card with
32 KiB clusters, the FAT has about 7.8 million entries: about 30 MiB to read over full-speed
USB at 0.85 MB/s. That matches the 37 seconds. A smaller card, or larger clusters, makes it
proportionally shorter.

## Testing without the device

[`tests/mkcard.py`]({{ site.repo }}/tests/mkcard.py) builds a real FAT32 image (MBR, boot
sector, FSInfo, two FATs, long names) holding generated test files. `make test` compiles
`fat.c` for the PC with a fake `sd_read()` that reads the image, and checks listings, sorting,
reads and seeks. `fsck.fat` accepts the image, so it is also a known-good example for students.

{: .exercise }
> 1. Mount the test image (`sudo mount -o loop,offset=1048576,ro build/test/good.img /mnt`) and
>    compare `ls` with what `fat_list()` returns.
> 2. Add `fat_write()` for an existing file without changing its size. Which blocks change?
> 3. Make the browser sort "Track 10" after "Track 9" (natural sort). Add a test for it.
