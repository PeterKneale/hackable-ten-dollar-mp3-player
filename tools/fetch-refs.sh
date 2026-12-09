#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Clone the upstream projects this repo draws on into ref/, at the commits it was written against.
set -e
cd "$(dirname "$0")/.." && mkdir -p ref && cd ref
get() {  # name url commit [sparse paths...]
    name=$1 url=$2 rev=$3; shift 3
    [ -d "$name" ] || git clone -q --filter=blob:none --no-checkout "$url" "$name"
    [ $# -gt 0 ] && git -C "$name" sparse-checkout set --no-cone "$@"
    git -C "$name" fetch -q --depth 1 origin "$rev" && git -C "$name" checkout -q "$rev"
    echo "ref/$name @ $rev"
}
get smartlink_flash https://github.com/ilyakurdyukov/smartlink_flash e5c62a8f59d35e1a9369adb6d1df45a604b0ead5
get auto-rockbox https://github.com/jaydens-tasty-slop/auto-rockbox 47686662b7b075f319881bd12fc794c9b6935acf
get rockbox https://github.com/jaydens-tasty-slop/rockbox 822b9f5e999122bc25738fc9746bb7a17bb48fa6 \
    firmware/target/arm/sl6801/ firmware/export/sl6801.h firmware/export/config/yp3.h
