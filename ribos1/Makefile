# RibOS 1.0 - a small graphical operating system written from scratch.
#
#   make                 build for arm64 (default): build/arm64/ribos.img
#   make run             boot it in QEMU's "virt" machine (ramfb display,
#                        virtio keyboard/tablet/network/disk)
#   make iso             build/arm64/ribos-arm64.iso: a UEFI bootable CD image
#                        (for UTM on Apple silicon Macs, or any arm64 UEFI VM)
#   make run-iso         boot the ISO in QEMU with UEFI firmware and UTM's
#                        default devices (USB keyboard/tablet, virtio-gpu, ...)
#   make ARCH=x86        build for 32-bit PCs: build/x86/kernel.elf
#   make ARCH=x86 iso    bootable CD/USB image with GRUB
#   make ARCH=x86 run    boot it in QEMU (PC with e1000 network card)
#   make test            headless boot test, screenshots in build/<arch>/test/
#   make test-iso        arm64: the same, booting the ISO through UEFI
#   make clean
#
# Extra QEMU options go in QEMU_EXTRA, e.g. on an Apple silicon Mac:
#   make run QEMU_EXTRA="-accel hvf -cpu host"
# On macOS use Homebrew's cross compiler: make CROSS=aarch64-elf-

ARCH ?= arm64
OUT  := build/$(ARCH)

COMMON_DIRS := kernel lib net gui apps fs drivers/common
CFLAGS_COMMON := -std=gnu11 -O2 -g -Wno-missing-field-initializers -ffreestanding -fno-pie -fno-pic -fno-stack-protector \
                 -fno-omit-frame-pointer -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns \
                 -U_FORTIFY_SOURCE -Wall -Wextra -Wno-unused-parameter -Iinclude -MMD -MP

ifeq ($(ARCH),arm64)
  CROSS    ?= aarch64-linux-gnu-
  CC       := $(CROSS)gcc
  LD       := $(CROSS)ld
  OBJCOPY  := $(CROSS)objcopy
  CFLAGS   := $(filter-out -fno-pie -fno-pic,$(CFLAGS_COMMON)) -fpie -march=armv8-a \
              -mno-outline-atomics -fno-math-errno -Iarch/arm64/include -Idrivers/virt
  LDFLAGS_ARCH := -pie --no-dynamic-linker -z notext
  ARCH_DIRS := arch/arm64 drivers/virt
  LDSCRIPT := arch/arm64/linker.ld
  TARGET   := $(OUT)/ribos.img
  QEMU     := qemu-system-aarch64
  QEMU_RUN := $(QEMU) -M virt -cpu cortex-a72 -m 256 -kernel $(OUT)/ribos.img \
              -device ramfb -device virtio-keyboard-device -device virtio-tablet-device \
              -netdev user,id=net0 -device virtio-net-device,netdev=net0 \
              -drive file=$(OUT)/disk.img,if=none,format=raw,id=hd0 -device virtio-blk-device,drive=hd0 \
              -rtc base=localtime -serial stdio $(QEMU_EXTRA)
else ifeq ($(ARCH),x86)
  CC       := gcc
  LD       := ld
  AS       := nasm
  CFLAGS   := $(CFLAGS_COMMON) -m32 -march=i686 -fno-stack-clash-protection -fcf-protection=none \
              -Iarch/x86/include -Idrivers/pc
  ARCH_DIRS := arch/x86 drivers/pc
  LDSCRIPT := arch/x86/linker.ld
  LDFLAGS_ARCH := -m elf_i386
  TARGET   := $(OUT)/kernel.elf
  QEMU     := qemu-system-i386
  QEMU_RUN := $(QEMU) -m 128 -vga std -kernel $(OUT)/kernel.elf -nic user,model=e1000 \
              -drive file=$(OUT)/disk.img,format=raw,if=ide,index=0 -rtc base=localtime -serial stdio $(QEMU_EXTRA)
else
  $(error ARCH must be arm64 or x86)
endif

SRC_C   := $(foreach d,$(COMMON_DIRS) $(ARCH_DIRS),$(wildcard $(d)/*.c))
SRC_S   := $(foreach d,$(ARCH_DIRS),$(wildcard $(d)/*.S))
SRC_ASM := $(foreach d,$(ARCH_DIRS),$(wildcard $(d)/*.asm))
OBJ     := $(patsubst %.c,$(OUT)/%.o,$(SRC_C)) $(patsubst %.S,$(OUT)/%.S.o,$(SRC_S)) \
           $(patsubst %.asm,$(OUT)/%.asm.o,$(SRC_ASM))

# ---- programs that run from disk (arm64): programs/<name>/*.c -> <Name>.exe,
# built into the kernel and copied to C:\Program Files\RibOS Samples
ifeq ($(ARCH),arm64)
  PROGRAMS    := $(filter-out sdk,$(notdir $(patsubst %/,%,$(wildcard programs/*/))))
  PROG_EXES   := $(patsubst %,$(OUT)/programs/%.exe,$(PROGRAMS))
  PROG_CFLAGS := -std=gnu11 -O2 -ffreestanding -fno-builtin -fno-pie -fno-pic -fno-stack-protector \
                 -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -march=armv8-a \
                 -mno-outline-atomics -Wall -Wextra -Wno-unused-parameter -Iprograms/sdk -Iinclude
  PROG_SDK    := $(OUT)/programs/sdk/crt0.o $(OUT)/programs/sdk/libribos.o $(OUT)/programs/sdk/font.o
endif
OBJ += $(OUT)/programs_blob.o

# ---- Windows programs (arm64): RibOS's own kernel32/user32/gdi32/msvcrt.dll,
# built from win32/dll as real ARM64 DLLs with clang and lld-link, and the
# sample Windows programs in win32/samples/<name>/ (see win32/README.md).
# They are built into the kernel and copied to C:\Windows\System32 and
# C:\Program Files\Windows Samples when RibOS starts.
ifeq ($(ARCH),arm64)
  WIN_CC      ?= clang
  WIN_LINK    ?= lld-link
  WIN_RC      ?= llvm-rc
  WIN_CFLAGS  := --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
                 -mno-stack-arg-probe -fno-math-errno -Wall -Wno-unused-parameter -Iwin32/include
  WIN_DLL_CFLAGS := $(WIN_CFLAGS) -Iinclude -Wno-dll-attribute-on-redeclaration -Wno-empty-body
  WOUT        := $(OUT)/win32
  WIN_DLLS    := kernel32 gdi32 user32 msvcrt advapi32 ws2_32 comctl32 comdlg32 winmm
  WIN_DLL_FILES := $(patsubst %,$(WOUT)/%.dll,$(WIN_DLLS) ribx64)
  # the same samples built for x64 PCs, run by ribx64.dll
  WIN_X64_CFLAGS := $(subst aarch64-pc-windows-msvc,x86_64-pc-windows-msvc,$(WIN_CFLAGS))
  WIN_X64_LIBS := $(patsubst %,$(WOUT)/x64/%.lib,$(WIN_DLLS))
  WIN_X64_EXES = $(patsubst %,$(WOUT)/x64/samples/%.exe,$(WIN_SAMPLES))
  WIN_SAMPLES := $(notdir $(patsubst %/,%,$(wildcard win32/samples/*/)))
  WIN_SAMPLE_EXES := $(patsubst %,$(WOUT)/samples/%.exe,$(WIN_SAMPLES))
  WIN_HDRS    := $(wildcard win32/include/*.h) win32/dll/w32.h include/abi.h
  # kernel-mode drivers: win32/drivers/<name>/*.c -> <name>.sys, put in
  # C:\Windows\System32\drivers and loaded by kernel/ntos.c at start-up
  # Windows programs that are part of RibOS: win32/system/<name>/ -> C:\Windows\System32
  WIN_SYSTEM  := $(notdir $(patsubst %/,%,$(wildcard win32/system/*/)))
  WIN_SYSTEM_EXES := $(patsubst %,$(WOUT)/system/%.exe,$(WIN_SYSTEM))
  WIN_DRIVERS := $(notdir $(patsubst %/,%,$(wildcard win32/drivers/*/)))
  WIN_SYS_FILES := $(patsubst %,$(WOUT)/drivers/%.sys,$(WIN_DRIVERS))
endif

.PHONY: all iso run run-iso test test-iso test-install test-windows test-x64 test-https test-sound clean programs

all: $(TARGET)

programs: $(PROG_EXES)

$(OUT)/kernel.elf: $(OBJ) $(LDSCRIPT)
	$(LD) -T $(LDSCRIPT) -nostdlib -z max-page-size=0x1000 -z noexecstack $(LDFLAGS_ARCH) -o $@ $(OBJ)
	@echo "Built $@"

$(OUT)/ribos.img: $(OUT)/kernel.elf
	$(OBJCOPY) -O binary $< $@
	@echo "Built $@ (arm64 Linux-style boot image)"

$(OUT)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__ASSEMBLY__ -c $< -o $@

$(OUT)/%.asm.o: %.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf32 $< -o $@

$(OUT)/programs/sdk/crt0.o: programs/sdk/crt0.S
	@mkdir -p $(dir $@)
	$(CC) $(PROG_CFLAGS) -c $< -o $@

$(OUT)/programs/sdk/libribos.o: programs/sdk/libribos.c programs/sdk/ribos.h include/abi.h
	@mkdir -p $(dir $@)
	$(CC) $(PROG_CFLAGS) -c $< -o $@

$(OUT)/programs/sdk/font.o: gui/font8x16.c
	@mkdir -p $(dir $@)
	$(CC) $(PROG_CFLAGS) -c $< -o $@

.SECONDEXPANSION:
$(OUT)/programs/%.exe: $$(wildcard programs/$$*/*.c) $(PROG_SDK) programs/sdk/user.ld programs/sdk/ribos.h include/abi.h
	@mkdir -p $(dir $@)
	$(CC) $(PROG_CFLAGS) -static -nostdlib -no-pie -Wl,-T,programs/sdk/user.ld -Wl,--build-id=none \
	      -Wl,-z,max-page-size=4096 -Wl,-z,noexecstack -Wl,--no-warn-rwx-segments -o $@ $(PROG_SDK) $(wildcard programs/$*/*.c) -lgcc
	@echo "Built $@"

# the Windows DLLs: each imports from the ones before it
$(WOUT)/%.o: win32/dll/%.c $(WIN_HDRS)
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_DLL_CFLAGS) -DRIB_DLL_$(shell echo $* | tr a-z A-Z) -c $< -o $@

$(WOUT)/font_%.c: gui/font_%.c
	@mkdir -p $(dir $@)
	sed 's|#include "gui.h"|#include "shim/gui.h"|' $< > $@

$(WOUT)/font_%.o: $(WOUT)/font_%.c win32/dll/shim/gui.h
	$(WIN_CC) $(WIN_DLL_CFLAGS) -Iwin32/dll -c $< -o $@

WIN_LINK_DLL = $(WIN_LINK) /nologo /dll /noentry /machine:arm64 /nodefaultlib /out:$@ /implib:$(basename $@).lib

$(WOUT)/kernel32.dll: $(WOUT)/kernel32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o
	$(WIN_LINK_DLL) $^

$(WOUT)/gdi32.dll: $(WOUT)/gdi32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/font_ui.o $(WOUT)/font_big.o $(WOUT)/kernel32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib

$(WOUT)/user32.dll: $(WOUT)/user32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll $(WOUT)/gdi32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib $(WOUT)/gdi32.lib

$(WOUT)/msvcrt.dll: $(WOUT)/msvcrt.o $(WOUT)/w32lib.o $(WOUT)/kernel32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib

$(WOUT)/winmm.dll: $(WOUT)/winmm.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll $(WOUT)/user32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib $(WOUT)/user32.lib

$(WOUT)/comdlg32.dll: $(WOUT)/comdlg32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll $(WOUT)/user32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib $(WOUT)/user32.lib

$(WOUT)/comctl32.dll: $(WOUT)/comctl32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll $(WOUT)/user32.dll $(WOUT)/gdi32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib $(WOUT)/user32.lib $(WOUT)/gdi32.lib

$(WOUT)/ws2_32.dll: $(WOUT)/ws2_32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib

$(WOUT)/advapi32.dll: $(WOUT)/advapi32.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib

$(WOUT)/ribx64.dll: $(WOUT)/ribx64.o $(WOUT)/w32lib.o $(WOUT)/w32mem.o $(WOUT)/kernel32.dll
	$(WIN_LINK_DLL) $(filter %.o,$^) $(WOUT)/kernel32.lib

$(WOUT)/ntoskrnl.lib: win32/ddk/ntoskrnl.def
	@mkdir -p $(dir $@)
	$(WIN_LINK) /lib /nologo /def:$< /machine:arm64 /out:$@

$(WOUT)/drivers/%.sys: $$(wildcard win32/drivers/$$*/*.c) win32/ddk/ntddk.h $(WOUT)/ntoskrnl.lib
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_CFLAGS) -Iwin32/ddk -c $(wildcard win32/drivers/$*/*.c) -o $(WOUT)/drivers/$*.o
	$(WIN_LINK) /nologo /machine:arm64 /nodefaultlib /driver /subsystem:native /entry:DriverEntry /out:$@ \
	    $(WOUT)/drivers/$*.o $(WOUT)/ntoskrnl.lib
	@echo "Built $@"

# import libraries for x64 programs, from the ARM64 DLLs' exports
$(WOUT)/x64/%.lib: $(WOUT)/%.dll tools/pe_exports.py
	@mkdir -p $(dir $@)
	python3 tools/pe_exports.py $< $(WOUT)/x64/$*.def
	$(WIN_LINK) /lib /nologo /def:$(WOUT)/x64/$*.def /machine:x64 /out:$@

$(WOUT)/x64/crt/%.o: win32/crt/%.c $(WIN_HDRS)
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_X64_CFLAGS) -c $< -o $@

$(WOUT)/x64/samples/%.exe: $$(wildcard win32/samples/$$*/*.c) $$(wildcard win32/samples/$$*/*.h) $$(call SAMPLE_RES,$$*) $(WIN_HDRS) $(WIN_X64_LIBS) $(WOUT)/x64/crt/console.o $(WOUT)/x64/crt/gui.o
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_X64_CFLAGS) -c $(wildcard win32/samples/$*/*.c) -o $(WOUT)/x64/samples/$*.o
	if grep -q WinMain $(wildcard win32/samples/$*/*.c); then \
	    $(WIN_LINK) /nologo /machine:x64 /nodefaultlib /subsystem:windows /entry:WinMainCRTStartup /out:$@ \
	        $(WOUT)/x64/crt/gui.o $(WOUT)/x64/samples/$*.o $(call SAMPLE_RES,$*) $(WIN_X64_LIBS); \
	else \
	    $(WIN_LINK) /nologo /machine:x64 /nodefaultlib /subsystem:console /entry:mainCRTStartup /out:$@ \
	        $(WOUT)/x64/crt/console.o $(WOUT)/x64/samples/$*.o $(call SAMPLE_RES,$*) $(WIN_X64_LIBS); \
	fi
	@echo "Built $@ (x64)"

$(WOUT)/crt/%.o: win32/crt/%.c $(WIN_HDRS)
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_CFLAGS) -c $< -o $@

# a sample's resources: a .rc file next to its .c, compiled with llvm-rc
SAMPLE_RES = $(if $(wildcard win32/samples/$(1)/*.rc),$(WOUT)/res/$(1).res)
$(WOUT)/res/%.res: $$(wildcard win32/samples/$$*/*.rc) $$(wildcard win32/samples/$$*/*.h) win32/include/winres.h
	@mkdir -p $(dir $@)
	$(WIN_RC) -I win32/include -I win32/samples/$* -fo $@ $(wildcard win32/samples/$*/*.rc)

# a sample with a WinMain is a GUI program; otherwise a console one
$(WOUT)/samples/%.exe: $$(wildcard win32/samples/$$*/*.c) $$(wildcard win32/samples/$$*/*.h) $$(call SAMPLE_RES,$$*) $(WIN_HDRS) $(WIN_DLL_FILES) $(WOUT)/crt/console.o $(WOUT)/crt/gui.o
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_CFLAGS) -c $(wildcard win32/samples/$*/*.c) -o $(WOUT)/samples/$*.o
	if grep -q WinMain $(wildcard win32/samples/$*/*.c); then \
	    $(WIN_LINK) /nologo /machine:arm64 /nodefaultlib /subsystem:windows /entry:WinMainCRTStartup /out:$@ \
	        $(WOUT)/crt/gui.o $(WOUT)/samples/$*.o $(call SAMPLE_RES,$*) $(patsubst %,$(WOUT)/%.lib,$(WIN_DLLS)); \
	else \
	    $(WIN_LINK) /nologo /machine:arm64 /nodefaultlib /subsystem:console /entry:mainCRTStartup /out:$@ \
	        $(WOUT)/crt/console.o $(WOUT)/samples/$*.o $(call SAMPLE_RES,$*) $(patsubst %,$(WOUT)/%.lib,$(WIN_DLLS)); \
	fi
	@echo "Built $@"

# the same for RibOS's own Windows programs
$(WOUT)/system/%.exe: $$(wildcard win32/system/$$*/*.c) $(WIN_HDRS) $(WIN_DLL_FILES) $(WOUT)/crt/console.o $(WOUT)/crt/gui.o
	@mkdir -p $(dir $@)
	$(WIN_CC) $(WIN_CFLAGS) -c $(wildcard win32/system/$*/*.c) -o $(WOUT)/system/$*.o
	if grep -q WinMain $(wildcard win32/system/$*/*.c); then \
	    $(WIN_LINK) /nologo /machine:arm64 /nodefaultlib /subsystem:windows /entry:WinMainCRTStartup /out:$@ \
	        $(WOUT)/crt/gui.o $(WOUT)/system/$*.o $(patsubst %,$(WOUT)/%.lib,$(WIN_DLLS)); \
	else \
	    $(WIN_LINK) /nologo /machine:arm64 /nodefaultlib /subsystem:console /entry:mainCRTStartup /out:$@ \
	        $(WOUT)/crt/console.o $(WOUT)/system/$*.o $(patsubst %,$(WOUT)/%.lib,$(WIN_DLLS)); \
	fi
	@echo "Built $@"

# everything built into the kernel, each as "where it goes on C:=the file",
# with "|" for a space
cap = $(shell python3 -c "import sys; n=sys.argv[1]; print(n[:1].upper()+n[1:])" $(1))
BLOB_FILES := $(foreach p,$(PROG_EXES),Program|Files/RibOS|Samples/$(call cap,$(notdir $(p)))=$(p)) \
              $(foreach d,$(WIN_DLL_FILES),Windows/System32/$(notdir $(d))=$(d)) \
              $(foreach d,$(WIN_SYSTEM_EXES),Windows/System32/$(notdir $(d))=$(d)) \
              $(foreach d,$(WIN_SYS_FILES),Windows/System32/drivers/$(notdir $(d))=$(d)) \
              $(foreach s,$(WIN_SAMPLES),Program|Files/Windows|Samples/$(shell tr ' ' '|' < win32/samples/$(s)/name.txt)=$(WOUT)/samples/$(s).exe) \
              $(foreach s,$(WIN_SAMPLES),Program|Files|(x64)/Windows|Samples/$(shell tr ' ' '|' < win32/samples/$(s)/name.txt)=$(WOUT)/x64/samples/$(s).exe)

$(OUT)/programs_blob.c: $(wildcard win32/samples/*/name.txt) $(PROG_EXES) $(WIN_DLL_FILES) $(WIN_SYS_FILES) $(WIN_SYSTEM_EXES) $(WIN_SAMPLE_EXES) $(WIN_X64_EXES) tools/mkblob.py
	@mkdir -p $(OUT)
	python3 tools/mkblob.py $@ $(foreach f,$(BLOB_FILES),'$(f)')

$(OUT)/programs_blob.o: $(OUT)/programs_blob.c
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/disk.img:
	@mkdir -p $(OUT)
	python3 tools/mkdisk.py $@ 512

ifeq ($(ARCH),arm64)
ISO := $(OUT)/ribos-arm64.iso
UEFI_CODE ?= $(firstword $(wildcard /usr/share/AAVMF/AAVMF_CODE.fd /usr/share/qemu-efi-aarch64/QEMU_EFI.fd \
                                    /opt/homebrew/share/qemu/edk2-aarch64-code.fd /usr/local/share/qemu/edk2-aarch64-code.fd))
else
ISO := $(OUT)/ribos1.iso
endif

iso: $(ISO)

# UEFI looks for \EFI\BOOT\BOOTAA64.EFI on a FAT "EFI system partition";
# on a CD that partition is a floppy-sized image pointed to by El Torito.
$(OUT)/ribos-arm64.iso: $(OUT)/ribos.img README.md
	rm -rf $(OUT)/isodir $(OUT)/efiboot.img
	mkdir -p $(OUT)/isodir/EFI/BOOT
	cp $(OUT)/ribos.img $(OUT)/isodir/EFI/BOOT/BOOTAA64.EFI
	cp README.md $(OUT)/isodir/README.MD
	mformat -i $(OUT)/efiboot.img -C -f 2880 -v RIBOS ::
	mmd -i $(OUT)/efiboot.img ::/EFI ::/EFI/BOOT
	mcopy -i $(OUT)/efiboot.img $(OUT)/ribos.img ::/EFI/BOOT/BOOTAA64.EFI
	cp $(OUT)/efiboot.img $(OUT)/isodir/efiboot.img
	xorriso -as mkisofs -quiet -o $@ -V RIBOS1 -J -R -e efiboot.img -no-emul-boot \
	        -isohybrid-gpt-basdat $(OUT)/isodir
	@echo "Built $@"

$(OUT)/ribos1.iso: $(OUT)/kernel.elf arch/x86/grub/grub.cfg
	rm -rf $(OUT)/isodir
	mkdir -p $(OUT)/isodir/boot/grub
	cp $(OUT)/kernel.elf $(OUT)/isodir/boot/ribos.elf
	cp arch/x86/grub/grub.cfg $(OUT)/isodir/boot/grub/grub.cfg
	grub-mkrescue -o $@ $(OUT)/isodir 2>/dev/null
	@echo "Built $@"

run: $(TARGET) $(OUT)/disk.img
	$(QEMU_RUN)

# Roughly what UTM gives an arm64 Linux VM: UEFI, USB keyboard and tablet on
# an xHCI controller, a virtio-gpu display, virtio network and disk on PCI,
# and the ISO as a USB CD drive.
run-iso: $(ISO) $(OUT)/disk.img
	cp $(dir $(UEFI_CODE))$(subst CODE,VARS,$(notdir $(UEFI_CODE))) $(OUT)/efivars.fd 2>/dev/null || \
	    dd if=/dev/zero of=$(OUT)/efivars.fd bs=1M count=64
	$(QEMU) -M virt -cpu cortex-a72 -m 1024 \
	    -drive if=pflash,format=raw,readonly=on,file=$(UEFI_CODE) -drive if=pflash,format=raw,file=$(OUT)/efivars.fd \
	    -device virtio-gpu-pci -device qemu-xhci,id=usb -device usb-kbd,bus=usb.0 -device usb-tablet,bus=usb.0 \
	    -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
	    -drive if=none,id=cd,media=cdrom,readonly=on,file=$(ISO) -device usb-storage,drive=cd,bus=usb.0,bootindex=0 \
	    -drive if=none,id=hd0,format=raw,file=$(OUT)/disk.img -device virtio-blk-pci,drive=hd0 \
	    -rtc base=localtime -serial stdio $(QEMU_EXTRA)

test: $(TARGET)
	python3 tools/qemu-test.py --arch $(ARCH) $(TARGET) $(OUT)/test
ifeq ($(ARCH),arm64)
	grep -q "smp: 4 processors running" $(OUT)/test/serial.log
endif

# arm64: boot the ISO through UEFI with UTM's default devices
test-iso: $(ISO)
	python3 tools/qemu-test.py --arch arm64 --uefi --devices utm $(ISO) $(OUT)/test-iso
	grep -q "smp: 4 processors running" $(OUT)/test-iso/serial.log

# arm64: run Setup from the ISO onto a blank disk, then start from the disk
# alone and log on
test-install: $(ISO)
	@mkdir -p $(OUT)/test-install
	truncate -s 0 $(OUT)/test-install/disk.img
	truncate -s 256M $(OUT)/test-install/disk.img
	python3 tools/qemu-test.py --arch arm64 --uefi --devices utm --disk $(OUT)/test-install/disk.img \
	        --script tools/test-install.txt $(ISO) $(OUT)/test-install/setup
	python3 tools/qemu-test.py --arch arm64 --uefi --devices utm --no-cd --disk $(OUT)/test-install/disk.img \
	        --script tools/test-installed.txt $(ISO) $(OUT)/test-install/installed
	grep -q "RibFS on .*partition 2" $(OUT)/test-install/installed/serial.log
	@echo "PASSED: RibOS installed itself and started from the disk"

# arm64: run the sample Windows programs and check that they ran and ended well
test-windows: $(TARGET)
	python3 tools/qemu-test.py --arch arm64 --script tools/test-windows.txt $(TARGET) $(OUT)/test-windows
	grep -q "WinHello.exe (pid [0-9]*) ended, code 0" $(OUT)/test-windows/serial.log
	grep -q "started Snake.exe" $(OUT)/test-windows/serial.log
	grep -q "Threads.exe (pid [0-9]*) ended, code 0" $(OUT)/test-windows/serial.log
	grep -q "started Resource Demo.exe" $(OUT)/test-windows/serial.log
	grep -q "started Common Controls.exe" $(OUT)/test-windows/serial.log
	grep -q "started Win32 Demo.exe" $(OUT)/test-windows/serial.log
	grep -q "started regedit.exe" $(OUT)/test-windows/serial.log
	! grep -q "crashed" $(OUT)/test-windows/serial.log

# arm64: Media Player through an HD Audio card that QEMU records to a WAV file
test-sound: $(TARGET)
	@mkdir -p $(OUT)/test-sound
	python3 tools/qemu-test.py --arch arm64 --script tools/test-sound.txt \
	    --qemu-arg=-audiodev --qemu-arg=wav,id=snd0,path=$(OUT)/test-sound/out.wav \
	    --qemu-arg=-device --qemu-arg=intel-hda --qemu-arg=-device --qemu-arg=hda-output,audiodev=snd0 \
	    $(TARGET) $(OUT)/test-sound
	grep -q "boot: Sound: HD Audio" $(OUT)/test-sound/serial.log
	python3 tools/check-wav.py $(OUT)/test-sound/out.wav 523.25

# arm64: Internet Explorer over HTTPS, against a local TLS 1.3 server
test-https: $(TARGET)
	@mkdir -p $(OUT)/test-https
	python3 tools/tls-server.py 8443 $(OUT)/test-https/www 170 > $(OUT)/test-https/server.log 2>&1 &
	timeout 170 python3 -m http.server 8124 --directory $(OUT)/test-https/www > $(OUT)/test-https/http.log 2>&1 &
	sleep 3
	python3 tools/qemu-test.py --arch arm64 --script tools/test-https.txt $(TARGET) $(OUT)/test-https
	grep -q "tls: 10.0.2.2: connected, TLS 1.3" $(OUT)/test-https/serial.log
	test "$$(grep -c 'GET /' $(OUT)/test-https/server.log)" -ge 2
	! grep "tls:" $(OUT)/test-https/serial.log | grep -v connected
	grep -q "curl.exe (pid [0-9]*) ended, code 0" $(OUT)/test-https/serial.log
	grep -q "GET /index.html" $(OUT)/test-https/http.log
	@echo "PASSED: HTTPS pages loaded over TLS 1.3, and curl.exe fetched a page with Windows Sockets"

test-x64: $(TARGET)
	python3 tools/qemu-test.py --arch arm64 --script tools/test-x64.txt $(TARGET) $(OUT)/test-x64
	grep -q "WinHello.exe (pid [0-9]*) ended, code 0" $(OUT)/test-x64/serial.log
	grep -q "started Mandelbrot.exe" $(OUT)/test-x64/serial.log
	grep -q "started Win32 Demo.exe" $(OUT)/test-x64/serial.log
	grep -q "ntos: virtio_net.sys .*Running" $(OUT)/test-x64/serial.log
	grep -q "started winver.exe" $(OUT)/test-x64/serial.log
	! grep -q "crashed" $(OUT)/test-x64/serial.log
	@echo "PASSED: the Windows programs ran"

clean:
	rm -rf build

-include $(OBJ:.o=.d)
