# SPDX-License-Identifier: GPL-2.0-or-later
# Builds every program into build/. Each program compiles its own copy of the
# lib/ drivers with its own flags (the player wants the FPU and -O2, the small
# examples want -Os to fit the ROM's 7 KiB window), so objects go in a
# directory per program: build/<program>/<source path>.o
#
#   make            all programs
#   make test       host unit tests (no hardware)
#   make screens    render the tutorial's screen images from the UI code
#   make diagrams   render the tutorial's Manim diagrams (Docker)
#   make docs-serve preview the tutorial site (Docker)

CC   = clang
LD   = ld.lld
B    = build
ARCH = --target=arm-none-eabi -mcpu=cortex-m4 -mthumb
BASE = -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -Ilib

# svc/svc.c is auto-rockbox's flash writer, kept byte-identical. It only fits
# its 2560-byte window with exactly these flags: -Os, no -ffunction-sections.
SVC_FLAGS    = $(ARCH) -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wextra
SMALL_FLAGS  = $(ARCH) -Os $(BASE) -ffunction-sections -fdata-sections
PLAYER_FLAGS = $(ARCH) -mfloat-abi=hard -mfpu=fpv4-sp-d16 -O2 $(BASE) \
               -ffunction-sections -fdata-sections \
               -Iplayer -Iplayer/include -Ithird_party/minimp3 -Ithird_party/tjpgd

PROGRAMS = svc hello hello-flash keys sd player
all: $(PROGRAMS:%=$(B)/%.bin)

# program: sources, linker script, flags
svc_SRC          = svc/entry.S svc/svc.c
svc_LD           = svc/svc.ld
svc_FLAGS        = $(SVC_FLAGS)
hello_SRC        = examples/hello/start.S examples/hello/hello.c lib/lcd.c lib/hw.c
hello_LD         = lib/ram.ld
hello_FLAGS      = $(SMALL_FLAGS)
hello-flash_SRC  = examples/hello/start-flash.S examples/hello/hello.c lib/lcd.c lib/hw.c
hello-flash_LD   = lib/flash.ld
hello-flash_FLAGS = $(SMALL_FLAGS)
keys_SRC         = examples/keys/start.S examples/keys/keys.c lib/keys.c lib/lcd.c lib/hw.c
keys_LD          = lib/ram.ld
keys_FLAGS       = $(SMALL_FLAGS)
sd_SRC           = examples/sdcard/start.S examples/sdcard/sdtest.c lib/sd.c lib/hw.c
sd_LD            = lib/ram.ld
sd_FLAGS         = $(SMALL_FLAGS)
player_SRC       = player/start.S player/main.c player/browser.c player/nowplaying.c \
                   player/playback.c player/usbscreen.c player/ui.c player/fmt.c \
                   player/testops.c player/fault.c player/audio.c player/fat.c player/libc.c \
                   player/mp3.c player/config.c player/power.c player/usb.c player/meta.c \
                   lib/keys.c lib/hw.c lib/lcd.c lib/sd.c third_party/tjpgd/tjpgd.c
player_LD        = player/link.ld
player_FLAGS     = $(PLAYER_FLAGS)

HEADERS = $(wildcard lib/*.h player/*.h player/include/*.h third_party/*/*.h)

define program
$(1)_OBJ = $$(patsubst %,$(B)/$(1)/%.o,$$($(1)_SRC))
$(B)/$(1)/%.o: % $$(HEADERS)
	@mkdir -p $$(dir $$@)
	$$(CC) $$($(1)_FLAGS) -c $$< -o $$@
$(B)/$(1).elf: $$($(1)_OBJ) $$($(1)_LD)
	$$(LD) -T $$($(1)_LD) --gc-sections $$($(1)_OBJ) -o $$@
endef
$(foreach p,$(PROGRAMS),$(eval $(call program,$(p))))

$(B)/%.bin: $(B)/%.elf
	python3 -I tools/elf2bin.py $< $@

test:
	$(MAKE) -C tests

screens:
	$(MAKE) -C tests screens


diagrams:
	docker run --rm --user $$(id -u):$$(id -g) -v $(CURDIR)/docs:/manim \
	    manimcommunity/manim:stable sh diagrams/render.sh

# Ruby 3.1: the github-pages gem's Liquid fails on Ruby 3.2 and later
docs-serve:
	docker run --rm -it -p 4000:4000 -e HOME=/tmp -e BUNDLE_PATH=/tmp/bundle \
	    -v $(CURDIR)/docs:/srv/docs -w /srv/docs ruby:3.1 \
	    sh -c "bundle install && bundle exec jekyll serve --host 0.0.0.0"

clean:
	rm -rf $(B)

.PHONY: all test screens diagrams docs-serve clean
.SECONDARY:
