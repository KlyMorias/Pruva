SHELL := /bin/bash
CC := gcc
LD := ld
NASM := nasm
OUT := out
CA_DIR ?= third_party/mozilla
NETINC := -I$(CA_DIR) -Ithird_party/lwip/src/include -Inet -Ithird_party/bearssl/inc
COMMON := -std=gnu11 -Wall -Wextra -Iinclude -Isdk -I$(OUT)
BARE := -ffreestanding -fno-stack-protector -fno-ident -fno-asynchronous-unwind-tables -mno-red-zone -fpie
CFLAGS := $(COMMON) $(NETINC) $(BARE) -fdata-sections -ffunction-sections -fno-strict-aliasing -mno-avx -O2 -g -MMD -MP
SRC := office/flow.c office/model.c office/export.c office/expression.c paper/print.c paper/typeface.c $(wildcard kernel/*.c disk/*.c drivers/*.c ui/*.c apps/*.c installer/*.c net/*.c)
KOBJ := $(patsubst %.c,$(OUT)/%.o,$(SRC)) $(OUT)/boot/start.o $(OUT)/boot/vectors.o $(OUT)/boot/secondary.o

.PHONY: all clean test media samples
all: media samples
samples: $(OUT)/programs/form.pva
$(OUT):
	mkdir -p $@
$(OUT)/%.o: %.c Makefile | $(OUT)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fstack-protector-strong -mstack-protector-guard=global -fstack-clash-protection -c $< -o $@
$(OUT)/boot/%.o: boot/%.S | $(OUT)
	@mkdir -p $(@D)
	$(CC) $(BARE) -c $< -o $@
$(OUT)/kernel.elf: $(KOBJ) $(OUT)/libnet.a boot/link.ld
	$(LD) --gc-sections -nostdlib -static -pie --no-dynamic-linker -Bsymbolic -z max-page-size=4096 -T boot/link.ld -o $@ $(KOBJ) $(OUT)/libnet.a
	@if readelf -r $@ | grep 'R_X86' | grep -v 'RELATIVE'; then echo 'Unexpected relocations'; exit 1; fi
$(OUT)/core.bin: $(OUT)/kernel.elf
	objcopy -O binary $< $@
$(OUT)/BOOTX64.EFI: boot/efi.c include/boot.h | $(OUT)
	$(CC) $(COMMON) $(BARE) -fshort-wchar -Os -c $< -o $(OUT)/efi.o
	$(LD) -mi386pep --no-insert-timestamp --image-base 0x100000 --entry efi_main --subsystem 10 --enable-reloc-section -s -o $@ $(OUT)/efi.o
$(OUT)/%.bin: boot/%.asm | $(OUT)
	$(NASM) -f bin $< -o $@
$(OUT)/eltorito.bin: boot/bios.asm | $(OUT)
	$(NASM) -DCD -f bin $< -o $@
$(OUT)/image: scripts/image.c disk/format.c include/format.h include/boot.h | $(OUT)
	$(CC) $(COMMON) -O2 -fno-strict-aliasing scripts/image.c disk/format.c -o $@
NOTICES := third_party/minimp3/LICENSE third_party/dr_flac/LICENSE third_party/lwip/COPYING third_party/bearssl/LICENSE.txt third_party/mozilla/LICENSE.txt third_party/GPL-2.txt $(wildcard media/fonts/*.txt)
$(OUT)/LISANS.TXT: scripts/notices.py $(NOTICES) | $(OUT)
	python3 scripts/notices.py $@
media: $(OUT)/Pruva.iso $(OUT)/Pruva.img
$(OUT)/Pruva.iso $(OUT)/Pruva.img &: $(OUT)/image $(OUT)/core.bin $(OUT)/BOOTX64.EFI $(OUT)/mbr.bin $(OUT)/bios.bin $(OUT)/eltorito.bin $(OUT)/art.pack $(OUT)/LISANS.TXT docs/BASLA.TXT third_party/mozilla/certdata.txt
	mkdir -p $(OUT)/iso/KAYNAK
	cp $(OUT)/LISANS.TXT docs/BASLA.TXT $(OUT)/iso/
	cp third_party/mozilla/certdata.txt $(OUT)/iso/KAYNAK/
	cd $(OUT) && ./image
	xorriso -as mkisofs -quiet -r -J --modification-date=2026121800000000 --set_all_file_dates 2026121800000000 -V PRUVA -o $(OUT)/Pruva.iso -b bios.img -no-emul-boot -boot-load-size 8 -boot-info-table -eltorito-alt-boot -e efi.img -no-emul-boot $(OUT)/iso
clean:
	$(RM) -r out
-include $(KOBJ:.o=.d)
$(OUT)/Kiyida.wav: scripts/kiyi.py | $(OUT)
	python3 $< $@
$(OUT)/mipmap: scripts/mipmap.c kernel/png.c kernel/inflate.c include/png.h include/inflate.h include/boot.h | $(OUT)
	$(CC) $(COMMON) -O2 $(filter %.c,$^) -o $@
.PHONY: demo-media
demo-media: $(OUT)/Kiyida.wav
	scripts/ufuk.sh $(OUT)
ART_SOURCES := $(OUT)/programs/office.pva media/Pruva.pdf media/Ufuk.avi $(OUT)/mipmap $(OUT)/Kiyida.wav $(OUT)/programs/orbit.pva $(OUT)/programs/sand.pva $(OUT)/programs/codec.pva $(OUT)/programs/frame.pva $(OUT)/programs/paper.pva $(wildcard media/*.png media/icons/*.svg media/symbols/*.svg media/apps/*.svg media/fonts/*.otf media/fonts/*.ttf) scripts/art.py
$(OUT)/art.pack $(OUT)/assets.h &: $(ART_SOURCES) | $(OUT)
	python3 scripts/art.py $(OUT)
$(KOBJ): | $(OUT)/assets.h

LWIP := third_party/lwip/src
BEAR := third_party/bearssl/src
NETSRC := $(wildcard $(LWIP)/core/*.c $(LWIP)/core/ipv4/*.c $(BEAR)/*/*.c) $(LWIP)/netif/ethernet.c
NETOBJ := $(patsubst %.c,$(OUT)/%.o,$(NETSRC))
NETFLAGS := -I$(BEAR) -DBR_USE_URANDOM=0 -DBR_USE_UNIX_TIME=0 -DBR_RDRAND=0 -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0
$(OUT)/third_party/%.o: third_party/%.c | $(OUT)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(NETFLAGS) -Os -c $< -o $@
$(OUT)/libnet.a: $(NETOBJ)
	ar rcs $@ $^
-include $(NETOBJ:.o=.d)
CHECK_FLAGS := $(COMMON) -Ithird_party/bearssl/inc -O1 -g -DHOSTED -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie
$(OUT)/test-http: tests/http.c tests/host_pages.c net/ipv4.c kernel/inflate.c net/response.c net/url.c net/reader.c net/form.c kernel/text.c kernel/lib.c include/http.h include/reader.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check
check: $(OUT)/test-http
	$(OUT)/test-http
HOST_UI := kernel/agenda.c kernel/ical.c kernel/record.c office/flow.c office/model.c office/export.c office/expression.c paper/print.c paper/typeface.c kernel/avi.c net/ipv4.c tests/layout.c tests/host_pages.c kernel/textops.c kernel/sheet.c kernel/formula.c kernel/inflate.c kernel/png.c kernel/jpeg.c kernel/zip.c kernel/deflate.c kernel/wave.c kernel/task.c kernel/lib.c kernel/date.c kernel/text.c kernel/input.c net/url.c net/reader.c net/form.c $(wildcard ui/*.c apps/*.c installer/*.c disk/*.c)
$(OUT)/test-layout: $(HOST_UI) $(OUT)/libnet.a $(OUT)/assets.h $(wildcard include/*.h)
	$(CC) $(CHECK_FLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections $(HOST_UI) $(OUT)/libnet.a -o $@
.PHONY: layouts
layouts: $(OUT)/test-layout $(OUT)/art.pack
	mkdir -p .work/layout
	ASAN_OPTIONS=detect_leaks=0 $(OUT)/test-layout 800 600 $(OUT)/art.pack
	ASAN_OPTIONS=detect_leaks=0 $(OUT)/test-layout 1024 768 $(OUT)/art.pack
	ASAN_OPTIONS=detect_leaks=0 $(OUT)/test-layout 1920 1200 $(OUT)/art.pack
# Native application SDK. Fixed user virtual address, no runtime imports.
PVA_FLAGS := $(BARE) -std=gnu11 -Wall -Wextra -Werror -Isdk -fno-strict-aliasing -mno-avx -O2 -ffunction-sections -fdata-sections
define pruva_program
	@mkdir -p $(@D)
	$(CC) $(PVA_FLAGS) $(1) -c $< -o $(@:.pva=.o)
	$(LD) -nostdlib -static --gc-sections -T sdk/link.ld -o $(@:.pva=.elf) $(@:.pva=.o)
	objcopy -O binary $(@:.pva=.elf) $@
endef
FRAME_OBJECTS = $(OUT)/programs/frame.o $(addprefix $(OUT)/programs/film-,avi.o jpeg.o png.o inflate.o lib.o)
$(OUT)/programs/frame.o: user/frame.c include/frame_packet.h include/avi.h include/jpeg.h include/png.h include/base.h sdk/pruva.h sdk/worker.h
	@mkdir -p $(@D)
	$(CC) $(PVA_FLAGS) -Iinclude -c $< -o $@
$(OUT)/programs/film-%.o: kernel/%.c include/avi.h include/jpeg.h include/png.h include/inflate.h include/base.h include/wave.h
	@mkdir -p $(@D)
	$(CC) $(PVA_FLAGS) -Iinclude -c $< -o $@
$(OUT)/programs/frame.pva: $(FRAME_OBJECTS) sdk/link.ld
	$(LD) -nostdlib -static --gc-sections -T sdk/link.ld -o $(@:.pva=.elf) $(FRAME_OBJECTS)
	objcopy -O binary $(@:.pva=.elf) $@
$(OUT)/programs/codec.pva: user/codec.c third_party/minimp3/minimp3.h third_party/dr_flac/dr_flac.h sdk/link.ld $(wildcard sdk/*.h)
	$(call pruva_program,-Ithird_party -fwrapv -fno-strict-overflow)
$(OUT)/programs/%.pva: user/%.c sdk/link.ld $(wildcard sdk/*.h)
	$(call pruva_program,)
$(OUT)/cases/ok.pva: tests/ring3.c sdk/link.ld sdk/pruva.h
	$(call pruva_program,)
$(OUT)/cases/fault.pva: tests/ring3.c sdk/link.ld sdk/pruva.h
	$(call pruva_program,-DTEST_FAULT)
$(OUT)/cases/probes.o: $(OUT)/cases/ok.pva $(OUT)/cases/fault.pva
	cd $(OUT)/cases && $(LD) -r -b binary -o probes.o ok.pva fault.pva
$(OUT)/cases/cpu.elf: $(KOBJ) $(OUT)/tests/cpu.o $(OUT)/cases/probes.o $(OUT)/libnet.a boot/link.ld
	$(LD) --wrap=ui_init -z noexecstack --gc-sections -nostdlib -static -pie --no-dynamic-linker -Bsymbolic -z max-page-size=4096 -T boot/link.ld -o $@ $(filter %.o %.a,$^)
$(OUT)/cases/CPU.img: $(OUT)/cases/cpu.elf $(OUT)/Pruva.img
	mkdir -p $(OUT)/cases/iso
	objcopy -O binary $< $(OUT)/cases/core.bin
	cp $(OUT)/{art.pack,LISANS.TXT,BOOTX64.EFI,mbr.bin,bios.bin,eltorito.bin} $(OUT)/cases/
	cd $(OUT)/cases && ../image && mv Pruva.img CPU.img
.PHONY: test-cpu
test-cpu: $(OUT)/cases/CPU.img
	python3 tests/cpu.py
$(OUT)/test-volume: disk/download.c disk/care.c disk/packing.c disk/packing.h disk/store.h kernel/agenda.c tests/volume.c tests/host_pages.c net/ipv4.c kernel/formula.c kernel/sheet.c kernel/inflate.c kernel/png.c kernel/jpeg.c kernel/zip.c kernel/deflate.c kernel/wave.c kernel/date.c disk/vault.c disk/backup.c disk/password.c $(OUT)/libnet.a disk/fat.c disk/exfat.c disk/archive.c disk/collection.c disk/exchange.c disk/store.c disk/batch.c disk/fs.c disk/appdata.c disk/storage.c disk/service.c disk/install.c disk/format.c kernel/lib.c kernel/text.c $(wildcard include/*.h)
	$(CC) $(CHECK_FLAGS) -fno-strict-aliasing $(filter %.c,$^) $(OUT)/libnet.a -o $@
.PHONY: check-volume check-packing
$(OUT)/test-packing: tests/packing.c disk/packing.c disk/packing.h include/care.h include/fs.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -Idisk $(filter %.c,$^) -o $@
check-packing: $(OUT)/test-packing
	$(OUT)/test-packing
check-volume: $(OUT)/test-volume $(OUT)/Pruva.img
	$(OUT)/test-volume $(OUT)/Pruva.img

$(OUT)/test-inflate: tests/inflate.c kernel/inflate.c kernel/deflate.c tests/host_pages.c include/inflate.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-inflate
check-inflate: $(OUT)/test-inflate
	set -o pipefail; python3 tests/inflate.py | $(OUT)/test-inflate
$(OUT)/test-png: tests/png.c kernel/inflate.c kernel/png.c include/png.h include/inflate.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-png
check-png: $(OUT)/test-png
	set -o pipefail; python3 tests/png.py | $(OUT)/test-png
$(OUT)/test-wave: tests/waveform.c kernel/wave.c include/wave.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-wave
check-wave: $(OUT)/test-wave
	$(OUT)/test-wave

.PHONY: check-edits
$(OUT)/test-edits: tests/edits.c kernel/textops.c kernel/text.c include/textops.h include/input.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-edits: $(OUT)/test-edits
	$(OUT)/test-edits

.PHONY: check-sheet
$(OUT)/test-sheet: tests/sheet.c kernel/sheet.c kernel/formula.c kernel/lib.c kernel/text.c include/sheet.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-sheet: $(OUT)/test-sheet
	$(OUT)/test-sheet

.PHONY: check-arena
$(OUT)/test-arena: tests/arena.c kernel/arena.c include/base.h include/boot.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-arena: $(OUT)/test-arena
	$(OUT)/test-arena

.PHONY: check-jpeg
$(OUT)/test-jpeg: tests/jpeg.c tests/host_pages.c kernel/jpeg.c include/jpeg.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-jpeg: $(OUT)/test-jpeg
	set -o pipefail; python3 tests/jpeg.py | $(OUT)/test-jpeg

.PHONY: check-zip
ZIP_C := kernel/zip.c kernel/deflate.c
$(OUT)/test-zip: tests/zip.c tests/host_pages.c $(ZIP_C) kernel/inflate.c kernel/text.c include/inflate.h include/zip.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-zip: $(OUT)/test-zip
	python3 tests/zip.py $(OUT)/test-zip

$(OUT)/test-codec: tests/codec.c user/codec.c sdk/codec.h sdk/pruva.h third_party/minimp3/minimp3.h third_party/dr_flac/dr_flac.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -Ithird_party -DCODEC_HOSTED -fwrapv -fno-strict-aliasing $(filter %.c,$^) -o $@
.PHONY: check-codec
check-codec: $(OUT)/test-codec
	python3 tests/codec.py $(OUT)/test-codec

.PHONY: check-display
$(OUT)/test-scaler: tests/scaler.c ui/display.c include/boot.h include/gfx.h $(OUT)/assets.h
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-display: $(OUT)/test-scaler
	$(OUT)/test-scaler

$(OUT)/test-avi: tests/avi.c tests/host_pages.c kernel/avi.c kernel/jpeg.c include/avi.h include/jpeg.h include/wave.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-avi
check-avi: $(OUT)/test-avi
	python3 tests/avi.py
.PHONY: check-typeface
$(OUT)/test-typeface: tests/typeface.c paper/typeface.c include/typeface.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-typeface: $(OUT)/test-typeface
	python3 tests/typeface.py
.PHONY: check-publish
PRINTER := paper/print.c paper/typeface.c office/model.c office/flow.c
$(OUT)/test-publish: tests/publish.c $(PRINTER) kernel/text.c kernel/sheet.c kernel/formula.c kernel/deflate.c kernel/lib.c tests/host_pages.c include/office.h include/flow.h include/print.h include/typeface.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
check-publish: $(OUT)/test-publish
	python3 tests/publish.py
PAPER_PARSE := paper/lexer.c paper/streams.c paper/reader.c kernel/inflate.c
PAPER_HEADERS := $(wildcard paper/*.h) include/paper.h include/typeface.h include/inflate.h
$(OUT)/test-book: tests/book.c $(PAPER_PARSE) $(PAPER_HEADERS) | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-book
check-book: $(OUT)/test-book check-publish
	python3 tests/book.py
PAPER_RENDER := $(PAPER_PARSE) paper/vector.c paper/typeface.c paper/letters.c paper/render.c paper/image.c kernel/jpeg.c
$(OUT)/test-render: tests/render.c $(PAPER_RENDER) tests/host_pages.c kernel/text.c kernel/lib.c $(PAPER_HEADERS) paper/draw.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@

PAGE_OBJECTS := $(patsubst %.c,$(OUT)/programs/page/%.o,$(PAPER_RENDER) user/paper.c kernel/lib.c)
$(OUT)/programs/page/%.o: %.c $(PAPER_HEADERS) include/paper_packet.h include/jpeg.h include/base.h sdk/worker.h sdk/pruva.h
	@mkdir -p $(@D)
	$(CC) $(PVA_FLAGS) -Iinclude -c $< -o $@
$(OUT)/programs/paper.pva: $(PAGE_OBJECTS) sdk/link.ld
	$(LD) -nostdlib -static --gc-sections -T sdk/link.ld -o $(@:.pva=.elf) $(PAGE_OBJECTS)
	objcopy -O binary $(@:.pva=.elf) $@
.PHONY: check-render
check-render: $(OUT)/test-render check-book
	python3 tests/render.py

.PHONY: check-primer guide
check-primer: $(OUT)/test-render media/Pruva.pdf
	python3 tests/primer.py
guide:
	python3 scripts/primer.py
	cp output/pdf/Pruva-Ilk-Adimlar.pdf media/Pruva.pdf

$(OUT)/test-paper-bounds: tests/paper_bounds.c $(PAPER_RENDER) tests/host_pages.c kernel/text.c kernel/lib.c $(PAPER_HEADERS) paper/draw.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-paper-bounds
check-paper-bounds: $(OUT)/test-paper-bounds media/Pruva.pdf
	$(OUT)/test-paper-bounds

.PHONY: check-acpi test-timers
$(OUT)/test-acpi: tests/acpi.c kernel/acpi.c include/firmware.h include/base.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections $(filter %.c,$^) -o $@
check-acpi: $(OUT)/test-acpi
	$(OUT)/test-acpi
test-timers: $(OUT)/cases/CPU.img
	python3 tests/timers.py

.PHONY: check-exfat
$(OUT)/test-exfat: tests/exfat.c disk/storage.c disk/fs.c disk/fat.c disk/exfat.c kernel/text.c kernel/lib.c include/exchange.h disk/exfat.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections $(filter %.c,$^) -o $@
check-exfat: $(OUT)/test-exfat
	python3 tests/exfat.py --fixtures
	$(OUT)/test-exfat .work/xf/usb4.img .work/xf/usb128.img .work/xf4/usb128.img

$(OUT)/test-canvas: tests/canvas.c tests/host_pages.c apps/ink.c kernel/png.c kernel/deflate.c kernel/inflate.c include/bitmap.h include/canvas.h include/gfx.h $(OUT)/assets.h
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -o $@
.PHONY: check-canvas
check-canvas: $(OUT)/test-canvas
	mkdir -p .work/ink
	$(OUT)/test-canvas
	python3 tests/canvas.py

OFFICE_INPUT := office/open.c office/model.c office/xml.c office/word.c office/book.c office/expression.c kernel/zip.c kernel/inflate.c kernel/lib.c kernel/sheet.c kernel/text.c
OFFICE_HEADERS := $(wildcard office/*.h) include/office.h include/sheet.h include/zip.h include/input.h include/inflate.h include/base.h
$(OUT)/test-office: tests/office.c $(OFFICE_INPUT) office/export.c kernel/deflate.c kernel/formula.c tests/host_pages.c $(OFFICE_HEADERS) | $(OUT)
	$(CC) $(CHECK_FLAGS) -Ioffice $(filter %.c,$^) -o $@
.PHONY: check-office
check-office: $(OUT)/test-office
	python3 tests/office.py

OFFICE_OBJECTS := $(patsubst %.c,$(OUT)/programs/format/%.o,$(OFFICE_INPUT) user/office.c)
$(OUT)/programs/format/%.o: %.c $(OFFICE_HEADERS) sdk/worker.h sdk/pruva.h
	@mkdir -p $(@D)
	$(CC) $(PVA_FLAGS) -Iinclude -c $< -o $@
$(OUT)/programs/office.pva: $(OFFICE_OBJECTS) sdk/link.ld
	$(LD) -nostdlib -static --gc-sections -T sdk/link.ld -o $(@:.pva=.elf) $(OFFICE_OBJECTS)
	objcopy -O binary $(@:.pva=.elf) $@

.PHONY: check-record
$(OUT)/test-record: tests/record.c tests/host_pages.c kernel/record.c kernel/wave.c include/record.h include/wave.h | $(OUT)
	$(CC) $(CHECK_FLAGS) $(filter %.c,$^) -lm -o $@
check-record: $(OUT)/test-record
	$(OUT)/test-record

.PHONY: check-blocks
$(OUT)/test-blocks: tests/blocks.c drivers/ata.c drivers/scsi.c disk/storage.c disk/fs.c disk/fat.c disk/exfat.c kernel/text.c kernel/lib.c include/exchange.h include/storage.h disk/exfat.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -Idrivers -ffunction-sections -fdata-sections -Wl,--gc-sections $(filter %.c,$^) -o $@
check-blocks: $(OUT)/test-blocks
	python3 tests/blocks.py

.PHONY: check-agenda
$(OUT)/test-agenda: tests/agenda.c kernel/date.c kernel/text.c kernel/lib.c kernel/agenda.c kernel/ical.c include/agenda.h include/fs.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections $(filter %.c,$^) -o $@
check-agenda: $(OUT)/test-agenda
	python3 tests/agenda.py

.PHONY: check-hid
$(OUT)/test-hid: tests/hid.c tests/host_pages.c drivers/usb_schedule.c drivers/usb_classic.h drivers/hid.c drivers/usb_device.c drivers/hid.h drivers/usb_device.h include/input.h include/base.h | $(OUT)
	$(CC) $(CHECK_FLAGS) -Idrivers -ffunction-sections -fdata-sections -Wl,--gc-sections $(filter %.c,$^) -o $@
check-hid: $(OUT)/test-hid
	$<
