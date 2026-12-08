CC     = clang
LD     = ld.lld
# auto-rockbox's payload flags; the service payload only just fits its 2560 bytes
CFLAGS = --target=arm-none-eabi -mcpu=cortex-m4 -mthumb -Os -ffreestanding \
         -fno-builtin -nostdlib -Wall -Wextra
B      = build

.PHONY: all clean
all: $(B)/svc.bin $(B)/hello.bin $(B)/hello-flash.bin $(B)/keys.bin

$(B)/%.o: payload/%.c | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/%.o: payload/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/hello-%.o: hello/%.c hello/font5x7.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/hello-%.o: hello/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/keys-%.o: keys/%.c | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/keys-%.o: keys/%.S | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/svc.elf: $(B)/entry.o $(B)/svc.o payload/svc.ld
	$(LD) -T payload/svc.ld --gc-sections $(B)/entry.o $(B)/svc.o -o $@
$(B)/hello.elf: $(B)/hello-start.o $(B)/hello-hello.o hello/hello.ld
	$(LD) -T hello/hello.ld --gc-sections $(B)/hello-start.o $(B)/hello-hello.o -o $@

$(B)/keys.elf: $(B)/keys-start.o $(B)/keys-keys.o hello/hello.ld
	$(LD) -T hello/hello.ld --gc-sections $(B)/keys-start.o $(B)/keys-keys.o -o $@

$(B)/hello-flash.elf: $(B)/hello-start-flash.o $(B)/hello-hello.o hello/flash.ld
	$(LD) -T hello/flash.ld --gc-sections $(B)/hello-start-flash.o $(B)/hello-hello.o -o $@

$(B)/%.bin: $(B)/%.elf
	python3 -I tools/elf2bin.py $< $@

$(B):
	mkdir -p $@

clean:
	rm -rf $(B)
