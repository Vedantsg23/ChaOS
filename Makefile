# Needs clang, lld and python3, nothing else.
CC = clang --target=i686-unknown-none-elf
WARN = -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
CFLAGS = -std=gnu17 -isystem $(shell clang -print-resource-dir)/include -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-unwind-tables \
         -fno-asynchronous-unwind-tables -march=i686 -mno-sse -mno-mmx -mno-80387 -msoft-float $(WARN)
LD = ld.lld -m elf_i386 --nostdlib

OUT = out
KERNEL = $(patsubst kernel/%,$(OUT)/kernel/%.o,$(wildcard kernel/*.c kernel/*.S))
LIB = $(OUT)/lib/text.c.o $(OUT)/lib/div64.c.o
FOR_PROGRAMS = $(OUT)/lib/program.c.o $(OUT)/lib/date.c.o $(LIB)
PROGRAMS = canvas sums bell calendar shapes
PROGRAM_FILES = $(foreach p,$(PROGRAMS),$(OUT)/$(p).elf)

all: $(OUT)/chaos.elf

$(OUT)/%.c.o: %.c $(wildcard lib/*.h kernel/*.h programs/*/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
# Programs may use the processor's fast arithmetic; the kernel saves it for them.
$(OUT)/programs/%.c.o: CFLAGS := $(filter-out -mno-sse -mno-mmx -mno-80387 -msoft-float -O2,$(CFLAGS)) -O2 -msse2 -mfpmath=sse -fno-math-errno
$(OUT)/lib/program.c.o $(OUT)/lib/date.c.o $(OUT)/lib/helper.c.o: CFLAGS := $(filter-out -mno-sse -mno-mmx -mno-80387 -msoft-float,$(CFLAGS)) -msse2 -mfpmath=sse -fno-math-errno
$(OUT)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) -c $< -o $@

define program
$(OUT)/$(1).elf: $(patsubst %,$(OUT)/%.o,$(wildcard programs/$(1)/*.c)) $(FOR_PROGRAMS) $(if $(filter canvas,$(1)),,$(OUT)/lib/helper.c.o) programs/program.ld
	$(LD) -T programs/program.ld $$(filter %.o,$$^) -o $$@
endef
$(foreach p,$(PROGRAMS),$(eval $(call program,$(p))))

$(OUT)/bundle.S: tools/bundle.py $(PROGRAM_FILES)
	python3 tools/bundle.py $(OUT) $(PROGRAMS)
$(OUT)/bundle.o: $(OUT)/bundle.S
	$(CC) -c $< -o $@
$(OUT)/chaos.elf: $(KERNEL) $(LIB) $(OUT)/bundle.o kernel/kernel.ld
	$(LD) -T kernel/kernel.ld $(filter %.o,$^) -o $@

clean:
	rm -rf $(OUT)
.PHONY: all clean

# ---- a disk to start from
$(OUT)/boot/%.bin: boot/%.S
	@mkdir -p $(dir $@)
	$(CC) -c $< -o $(OUT)/boot/$*.o
	ld.lld -m elf_i386 --oformat binary -e _start -Ttext $(if $(filter first,$*),0x7C00,0x8000) $(OUT)/boot/$*.o -o $@
$(OUT)/chaos.bin: $(OUT)/chaos.elf
	llvm-objcopy -O binary $< $@
$(OUT)/chaos.img: $(OUT)/boot/first.bin $(OUT)/boot/loader.bin $(OUT)/chaos.bin tools/image.py tools/disk.py
	cp $(OUT)/boot/first.bin $(OUT)/boot/loader.bin $(OUT)/
	python3 tools/image.py $(OUT) 32
image: $(OUT)/chaos.img
run: image
	qemu-system-i386 -m 256 -drive file=$(OUT)/chaos.img,format=raw
.PHONY: image run

# ---- what the website needs: the kernel for the page, and the disk to download
site: $(OUT)/chaos.img
	cp $(OUT)/chaos.elf web/public/chaos.elf
	cd $(OUT) && rm -f chaos.zip && python3 -c "import zipfile; zipfile.ZipFile('chaos.zip', 'w', zipfile.ZIP_DEFLATED, compresslevel=9).write('chaos.img')"
	cp $(OUT)/chaos.zip web/public/chaos.zip
.PHONY: site
