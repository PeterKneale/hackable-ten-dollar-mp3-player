---
title: "3. Setting up safely"
parent: "Part 1: The platform"
nav_order: 3
---

# 3. Setting up safely

{: .summary }
> Install the toolchain, give your user access to the player's USB recovery mode, check the
> connection and back up the flash before anything else. Key fact: hold **Down** through
> **RESET** and keep holding for 2 to 3 seconds to enter recovery mode.

## Tools

You need a C compiler that targets Arm, a linker, `make`, Python with `uv` and libusb.

**Debian or Ubuntu:**

```sh
sudo apt install make clang lld libusb-1.0-0
curl -LsSf https://astral.sh/uv/install.sh | sh
git clone https://github.com/PeterKneale/hackable-ten-dollar-mp3-player && cd hackable-ten-dollar-mp3-player
sudo cp tools/80-yp3.rules /etc/udev/rules.d/ && sudo udevadm control --reload
```

**macOS:** `brew install lld libusb uv`. Apple's clang already targets Arm. The tool must run
with `sudo` there, because only root can detach macOS's storage driver from the player.

No vendor SDK, no IDE and no Arm GCC are needed. `clang --target=arm-none-eabi` builds bare-metal
Cortex-M code on any normal clang install, and `ld.lld` links it.

The udev rule lets a normal user open the device with USB ID `301a:2800`, which is the boot ROM.
Without it, every command needs root.

## Recovery mode

1. Plug the player into the computer.
2. Hold **Down**.
3. Press and release **RESET** (a pinhole on the case) while still holding Down.
4. Keep holding Down for 2 to 3 seconds, then let go.

The screen stays dark. The computer sees a new USB device:

```console
$ lsusb -d 301a:2800
Bus 003 Device 042: ID 301a:2800 ...
```

The boot ROM checks the Down key once, early in reset. Unplugging and replugging USB does not
re-enter recovery mode while other code is running, because the player has a battery and never
loses power. Press RESET.

## First contact

`./yp3` builds everything, sets up the Python environment on first use and runs the host tool.
`info` only reads:

```console
$ ./yp3 info
SL6801 in ROM USB mode (serial 20201111000001)
  ...
  vtor     0x00800000
  cpuid    0x410fc241
  desc     0x00800de8
  ...
```

`0x410fc241` is the Arm CPUID for a Cortex-M4, revision r0p1. If you get this far, the toolchain,
USB permissions and the player all work.

## Back up the flash first

The player's own firmware lives in a 2 MiB SPI flash chip. Nothing in this tutorial writes to
it unless you run `flash` or `patch`, but take a backup now anyway:

```console
$ ./yp3 backup ~/yp3-backup.bin
/home/you/yp3-backup.bin: 2097152 bytes, CRC-checked (30 s)
```

{: .warning }
> Keep the backup **outside** the repository's `build/` folder (`make clean` deletes it), and do
> not publish it: it is the vendor's copyrighted firmware. `*.bin` is in `.gitignore` for that
> reason.

The tool checks a CRC of each part it reads against one the player computes, so a flaky cable
shows up as an error and not as a bad file.

## Run something

```sh
./yp3 run build/hello.bin
```

The panel lights up and says hello. The player is still in recovery mode afterwards: the
program ran, drew, returned to the ROM and sent a 64-byte reply. [Chapter 4](../running/boot-rom.html)
explains how.

## Tests without hardware

```sh
make test
```

This builds the player's file system, config, tag and playback code for your computer and runs
it against a generated SD card image (`tests/mkcard.py`). It needs no player. Use it while you
change code, then try the change on the device.

{: .exercise }
> 1. Run `./yp3 info` twice, once in recovery mode and once with the player switched on
>    normally. What does the tool print when the ROM is not there?
> 2. Run `sha256sum` on two backups taken one after the other. Are they identical? Which part of
>    the flash would you expect to change between uses of the player? (Hint: settings.)
