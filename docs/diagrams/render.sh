#!/bin/sh
# Render every tutorial diagram into assets/diagrams/. Run from docs/:
#   make diagrams   (Docker, manimcommunity/manim:stable)
# Static scenes: PNG of the last frame. Animated scenes: a looping GIF and a
# PNG still for print and for readers who prefer no motion.
set -eu
export HOME=/tmp                         # the image's home is not ours (--user)
cd "$(dirname "$0")"
OUT=../assets/diagrams
MEDIA=/tmp/manim-media
mkdir -p "$OUT"

still() {   # file Scene name
    manim -qh -s --format png --media_dir "$MEDIA" --disable_caching -v WARNING "$1" "$2"
    cp "$(find "$MEDIA/images" -name "$2*.png" | head -1)" "$OUT/$3.png"
}

anim() {    # file Scene name: mp4 from manim, then a small GIF (gif.py)
    manim -qm --media_dir "$MEDIA" --disable_caching -v WARNING "$1" "$2"
    mp4="$(find "$MEDIA/videos" -name "$2.mp4" -not -path '*partial*' | head -1)"
    python3 gif.py "$mp4" "$OUT/$3.gif"
    still "$1" "$2" "$3"
}

still memory_map.py   MemoryMap   memory-map
anim  boot_flow.py    BootFlow    boot-flow
still lcd_write.py    LcdWrite    lcd-write
still button_ladder.py ButtonLadder button-ladder
still sd_dma.py       SdDma       sd-dma
anim  fat32.py        Fat32       fat32-layout
anim  audio_ring.py   AudioRing   audio-ring
still usb_bot.py      UsbBot      usb-bot
still mp3_pipeline.py Mp3Pipeline mp3-pipeline
still power_pmu.py    PowerPmu    power-pmu

rm -rf "$MEDIA" __pycache__
ls -l "$OUT"
