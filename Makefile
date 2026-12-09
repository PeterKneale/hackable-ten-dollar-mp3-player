CC     = clang
LD     = ld.lld
# auto-rockbox's payload flags; the service payload only just fits its 2560 bytes
CFLAGS = --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -Os -ffreestanding \
         -fno-builtin -nostdlib -Wall -Wextra
B      = build

.PHONY: all clean
all: $(B)/svc.bin $(B)/hello.bin $(B)/hello-flash.bin $(B)/keys.bin $(B)/sd.bin $(B)/player.bin

$(B)/%.o: payload/%.c | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/%.o: payload/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/hello-%.o: hello/%.c hello/font5x7.h hello/lcd.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/hello-%.o: hello/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/keys-%.o: keys/%.c hello/lcd.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/keys-%.o: keys/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/sd-%.o: sd/%.c sd/sd.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/sd-%.o: sd/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

# The player: FPU on, -O2 for the decoder, own copies of the shared drivers
PCFLAGS = --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 \
          -O2 -ffreestanding -fno-builtin -nostdlib -Wall -Wextra -Iplayer/include
PLAYER_SRC = player/main.c player/audio.c player/fat.c player/keys.c player/hw.c player/libc.c \
             player/mp3.c player/config.c player/power.c player/usb.c hello/lcd.c sd/sd.c
PLAYER_OBJ = $(B)/player-start.o $(patsubst %.c,$(B)/p-%.o,$(subst /,-,$(PLAYER_SRC)))
$(B)/p-player-%.o: player/%.c | $(B)
	$(CC) $(PCFLAGS) -c $< -o $@
$(B)/p-hello-%.o: hello/%.c | $(B)
	$(CC) $(PCFLAGS) -c $< -o $@
$(B)/p-sd-%.o: sd/%.c | $(B)
	$(CC) $(PCFLAGS) -c $< -o $@
$(B)/player-start.o: player/start.S | $(B)
	$(CC) $(PCFLAGS) -c $< -o $@
$(B)/player.elf: $(PLAYER_OBJ) player/link.ld
	$(LD) -T player/link.ld --gc-sections $(PLAYER_OBJ) -o $@
$(PLAYER_OBJ): $(wildcard player/*.h) sd/sd.h hello/lcd.h hello/font5x7.h third_party/minimp3/minimp3.h

$(B)/svc.elf: $(B)/entry.o $(B)/svc.o payload/svc.ld
	$(LD) -T payload/svc.ld --gc-sections $(B)/entry.o $(B)/svc.o -o $@
$(B)/hello.elf: $(B)/hello-start.o $(B)/hello-hello.o $(B)/hello-lcd.o hello/hello.ld
	$(LD) -T hello/hello.ld --gc-sections $(B)/hello-start.o $(B)/hello-hello.o $(B)/hello-lcd.o -o $@

$(B)/keys.elf: $(B)/keys-start.o $(B)/keys-keys.o $(B)/hello-lcd.o hello/hello.ld
	$(LD) -T hello/hello.ld --gc-sections $(B)/keys-start.o $(B)/keys-keys.o $(B)/hello-lcd.o -o $@

$(B)/sd.elf: $(B)/sd-start.o $(B)/sd-sdtest.o $(B)/sd-sd.o hello/hello.ld
	$(LD) -T hello/hello.ld --gc-sections $(B)/sd-start.o $(B)/sd-sdtest.o $(B)/sd-sd.o -o $@

$(B)/hello-flash.elf: $(B)/hello-start-flash.o $(B)/hello-hello.o $(B)/hello-lcd.o hello/flash.ld
	$(LD) -T hello/flash.ld --gc-sections $(B)/hello-start-flash.o $(B)/hello-hello.o $(B)/hello-lcd.o -o $@

$(B)/%.bin: $(B)/%.elf
	python3 -I tools/elf2bin.py $< $@

$(B):
	mkdir -p $@

clean:
	rm -rf $(B)
