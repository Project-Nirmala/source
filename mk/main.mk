include build/config.mk
include build/rules.mk

.SUFFIXES:

ALIASES = bin/sh:bin/dash bin/ksh:bin/oksh bin/ranlib:bin/ar bin/gunzip:bin/gzip bin/zcat:bin/gzip bin/make:bin/nirmake bin/ld:bin/nirld bin/[:bin/test bin/poweroff:bin/reboot bin/halt:bin/reboot bin/swapoff:bin/swapon
ROOTETC = $(ROOTCOPY) build/rootfs/usr/share/doc/LICENSE \
          build/rootfs/usr/lib/crt0.o build/rootfs/usr/lib/libc.a build/rootfs/usr/lib/libm.a \
          build/rootfs/usr/share/examples/hello/hello.o build/rootfs/usr/include/.installed \
          build/rootfs/usr/share/limine/BOOTX64.EFI \
          build/rootfs/usr/lib/nircc/include/.installed

all: $(KERNEL) $(INITRD) $(ISO)

$(AUTOCONF): config.mk
	$(LOG) "CONF" "$@"
	$(Q)touch $@

$(KERNEL): $(OBJS)
	$(LOG) "LD" "$@"
	$(Q)$(LD) $(LDFLAGS) -o $@ $(OBJS)

build/rootfs/usr/lib/nircc/include/.installed: $(NIRCCHDRS)
	$(LOG) "INST" "build/rootfs/usr/lib/nircc/include/"
	@mkdir -p build/rootfs/usr/lib/nircc/include/
	$(Q)cp bin/nircc/include/stddef.h bin/nircc/include/stdarg.h bin/nircc/include/stdbool.h bin/nircc/include/stdalign.h bin/nircc/include/stdnoreturn.h bin/nircc/include/iso646.h bin/nircc/include/uchar.h bin/nircc/include/lim.h build/rootfs/usr/lib/nircc/include/
	@touch $@

build/rootfs/usr/lib/crt0.o: $(CRT0)
	$(LOG) "CP" "$@"
	@mkdir -p build/rootfs/usr/lib/
	$(Q)cp $(CRT0) $@

build/rootfs/usr/lib/libc.a: $(LIBC_A)
	$(LOG) "CP" "$@"
	@mkdir -p build/rootfs/usr/lib/
	$(Q)cp $(LIBC_A) $@

build/rootfs/usr/lib/libm.a:
	$(LOG) "AR" "$@"
	@mkdir -p build/rootfs/usr/lib/
	$(Q)printf '!<arch>\n' > $@

build/rootfs/usr/share/examples/hello/hello.o: rootfs/usr/share/examples/hello/hello.c $(AUTOCONF)
	$(LOG) "CC" "$@"
	@mkdir -p build/rootfs/usr/share/examples/hello/
	$(Q)$(CC) $(UCFLAGS) -c rootfs/usr/share/examples/hello/hello.c -o $@

build/rootfs/usr/include/.installed: $(SYSHDRS)
	$(LOG) "INST" "build/rootfs/usr/include/"
	@mkdir -p build/rootfs/usr/include/sys build/rootfs/usr/include/arpa build/rootfs/usr/include/netinet
	$(Q)cp lib/libc/include/*.h build/rootfs/usr/include/
	$(Q)cp lib/libc/include/sys/*.h include/sys/*.h build/rootfs/usr/include/sys/
	$(Q)cp lib/libc/include/arpa/*.h build/rootfs/usr/include/arpa/
	$(Q)cp lib/libc/include/netinet/*.h build/rootfs/usr/include/netinet/
	@touch $@

build/rootfs/usr/share/doc/LICENSE: LICENSE
	$(LOG) "CP" "$@"
	@mkdir -p build/rootfs/usr/share/doc/
	$(Q)cp LICENSE $@

$(INITRD): $(ROOTBINS) $(ROOTETC)
	$(LOG) "TAR" "$@"
	@for a in $(ALIASES); do cp -f "$(BUILD)/rootfs/$${a#*:}" "$(BUILD)/rootfs/$${a%%:*}"; done
	@chmod 644 "$(BUILD)/rootfs/etc/passwd"
	@chmod 600 "$(BUILD)/rootfs/etc/shadow" "$(BUILD)/rootfs/etc/doas.conf"
	@chmod 4755 "$(BUILD)/rootfs/bin/doas"
	@chmod 1777 "$(BUILD)/rootfs/tmp" "$(BUILD)/rootfs/var/tmp"
	$(Q)tar $(TARFLAGS) \
		-cf $@ -C $(BUILD)/rootfs $(TARDIRS)

$(LIMINE)/limine:
	$(LOG) "LIMINE" "$(LIMINE)"
	@test -d $(LIMINE) || tar xzf vendor/limine.tar.gz
	$(Q)cd $(LIMINE) && $(MAKE)

limine: $(LIMINE)/limine

iso: $(ISO)

$(ISO): $(KERNEL) $(INITRD) boot/limine.conf $(AUTOCONF) $(LIMINE)/limine scripts/iso.sh
	$(LOG) "ISO" "$@"
	$(Q)sh scripts/iso.sh $@ $(KERNEL) $(INITRD) $(LIMINE) $(BUILD)/iso "$(BOOT_TIMEOUT)" "$(CMDLINE)"

$(DISK):
	$(LOG) "DISK" "$@"
	$(Q)truncate -s $(DISKSIZE) $@

disk-reset:
	$(LOG) "RM" "$(DISK)"
	$(Q)rm -f $(DISK)

run: $(ISO) $(DISKDEP)
	$(LOG) "QEMU" "$(ISO)"
	$(Q)$(QEMU) $(QEMUFLAGS)

run-gui: $(ISO) $(DISKDEP)
	$(LOG) "QEMU" "$(ISO)"
	$(Q)$(QEMU) -M q35 -m $(QEMU_MEM) -smp $(QEMU_SMP) -cdrom $(ISO) $(QEMUCON) $(QEMUDISK) $(QEMUNET) -no-reboot -no-shutdown

debug: $(ISO) $(DISKDEP)
	$(LOG) "DEBUG" "$(ISO)"
	$(Q)$(QEMU) $(QEMUFLAGS) -s -S -d int,cpu_reset

test: $(KERNEL) $(INITRD)
	$(LOG) "TEST" "mkroot_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) -idirafter lib/libc/include -DLEMON_HOST_TEST tests/mkroot_test.c bin/install/src/mkroot.c \
		sys/fs/lemon_core.c lib/libdisk/gpt.c -o $(BUILD)/mkroot_test
	$(Q)$(BUILD)/mkroot_test
	$(LOG) "TEST" "fbcon_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) tests/fbcon_test.c sys/dev/fbcon.c sys/dev/font8x16.c -o $(BUILD)/fbcon_test
	$(Q)$(BUILD)/fbcon_test >/dev/null
	$(LOG) "TEST" "lemon_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) -DLEMON_HOST_TEST tests/lemon_test.c sys/fs/lemon_core.c -o $(BUILD)/lemon_test
	$(Q)$(BUILD)/lemon_test
	$(LOG) "TEST" "papaya_test"
	$(Q)$(HOSTCC) -O1 -g -fsanitize=address,undefined -Wall -Wextra -Ilib/libpapaya/include \
		tests/papaya_test.c lib/libpapaya/src/context.c lib/libpapaya/src/window.c \
		lib/libpapaya/src/buffer.c lib/libpapaya/src/compose.c lib/libpapaya/src/input.c \
		lib/libpapaya/src/event.c lib/libpapaya/src/format.c -o $(BUILD)/papaya_test
	$(Q)$(BUILD)/papaya_test

.PHONY: all iso run run-gui debug limine test disk-reset test-toolchain repo

build/rootfs/usr/share/limine/BOOTX64.EFI: $(LIMINE)/limine
	$(LOG) "CP" "$@"
	@mkdir -p build/rootfs/usr/share/limine
	$(Q)cp $(LIMINE)/BOOTX64.EFI $@

test-toolchain: $(INITRD)
	$(LOG) "TEST" "toolchain"
	$(Q)sh tests/toolchain_test.sh

repo: iso
	$(Q)scripts/sync-checksum.sh
	$(LOG) "REPO" "$(BUILD)/repo"
	$(Q)scripts/mkrepo.sh . $(BUILD) $(BUILD)/repo

.PHONY: repo
