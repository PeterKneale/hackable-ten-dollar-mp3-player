# svc: the flash and PMU service

`entry.S`, `svc.c` and `svc.ld` are copied unchanged from
[auto-rockbox](https://github.com/jaydens-tasty-slop/auto-rockbox) at commit
`47686662b7b075f319881bd12fc794c9b6935acf`, path
`src/auto_rockbox/targets/yp3/payload/`. They are licensed under the GNU GPL
version 2 (auto-rockbox's `LICENSE`).

They are kept byte-identical on purpose: this is the flash writer that was
tested on real hardware upstream, and a flash writer is the one piece of code
here that can brick a player. `tools/fetch-refs.sh` fetches upstream, so
`cmp svc/svc.c ref/auto-rockbox/src/auto_rockbox/targets/yp3/payload/svc.c`
checks it.

The build (`make build/svc.bin`) must use `-Os` without
`-ffunction-sections`, or the code no longer fits its 2560-byte window at
`0x806000`.
