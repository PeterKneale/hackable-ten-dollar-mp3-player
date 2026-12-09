# SPDX-License-Identifier: GPL-2.0-or-later
# Host tests: run from the top with `make test`. Needs a C compiler and uv.
ROOT = ..
B    = $(ROOT)/build/test
CC   = cc
CFLAGS = -DYP3_HOST -std=c11 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
         -I$(ROOT)/lib -I$(ROOT)/player -I$(ROOT)/third_party/minimp3 -I$(ROOT)/third_party/tjpgd
SRC  = host.c $(addprefix $(ROOT)/player/,fat.c config.c meta.c fmt.c playback.c mp3.c) \
       $(ROOT)/third_party/tjpgd/tjpgd.c

.PHONY: all
all: $(B)/host $(B)/good.img $(B)/bad.img
	$(B)/host $(B)/good.img $(B)/bad.img
	uv run -q --with unicorn --with pyusb python3 -I test_romread.py

$(B)/host: $(SRC) $(wildcard $(ROOT)/player/*.h $(ROOT)/lib/*.h) | $(B)
	$(CC) $(CFLAGS) $(SRC) -o $@

$(B)/good.img: mkcard.py | $(B)
	uv run -q mkcard.py $@
$(B)/bad.img: mkcard.py | $(B)
	uv run -q mkcard.py $@ bad

$(B):
	mkdir -p $@

# Screen images for the tutorial (docs/assets/screens), from the real UI code
SCREENS_SRC = screens.c $(addprefix $(ROOT)/player/,fat.c config.c meta.c fmt.c playback.c mp3.c \
              ui.c browser.c nowplaying.c usbscreen.c) $(ROOT)/third_party/tjpgd/tjpgd.c
.PHONY: screens
screens: $(B)/screens $(B)/demo.img
	mkdir -p $(B)/ppm
	$(B)/screens $(B)/demo.img $(B)/ppm
	uv run -q screens.py $(B)/ppm $(ROOT)/docs/assets/screens

$(B)/screens: $(SCREENS_SRC) $(wildcard $(ROOT)/player/*.h $(ROOT)/lib/*.h) | $(B)
	$(CC) $(CFLAGS) $(SCREENS_SRC) -o $@

$(B)/demo.img: mkcard.py | $(B)
	uv run -q mkcard.py $@ demo
