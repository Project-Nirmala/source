ifeq ($(V),1)
  Q   :=
  LOG  = @true
else
  Q   := @
  LOG  = @printf "  %-5s %s\n"
endif

ifeq ($(filter clean distclean,$(MAKECMDGOALS)),)
-include config.mk
endif

ifneq ($(or $(SELFTEST),$(TRACE)),)
$(error SELFTEST and TRACE are set in config.h)
endif

ifeq ($(strip $(CROSS)),)
ifneq ($(shell uname -s)-$(shell uname -m),Linux-x86_64)
CROSS := x86_64-elf-
endif
endif

CC       := $(CROSS)gcc
LD       := $(CROSS)ld
AR       := $(CROSS)ar
ARCH     := amd64
BUILD    := build
AUTOCONF := config.h
LIMINE   ?= limine
QEMU     ?= qemu-system-x86_64
QEMU_SMP ?= 4
CFLAGS   := -std=c11 -pedantic -O$(OPTLEVEL) $(DBGFLAG) -Wall -Wextra $(WERRFLAG) \
            -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie \
            -mno-red-zone -mcmodel=kernel -mno-sse -mno-sse2 -mno-mmx -mno-80387 \
            -fno-omit-frame-pointer -fno-asynchronous-unwind-tables -Wno-error=unused-but-set-variable \
            -Iinclude -Isys/include -Isys/arch/$(ARCH)/include -include $(AUTOCONF)
ASFLAGS  := $(DBGFLAG) -Isys/include
LDFLAGS  := -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack \
            -T sys/arch/$(ARCH)/linker.ld

SRCS_C   := $(wildcard sys/kern/*.c) $(wildcard sys/vm/*.c) $(wildcard sys/fs/*.c) \
            $(wildcard sys/dev/*.c) $(wildcard sys/net/*.c) $(wildcard sys/arch/$(ARCH)/*.c)
SRCS_S   := $(wildcard sys/arch/$(ARCH)/*.S)
OBJS     := $(patsubst %.c,$(BUILD)/%.o,$(SRCS_C)) $(patsubst %.S,$(BUILD)/%.o,$(SRCS_S))

KERNEL   := $(BUILD)/nirmala
INITRD   := $(BUILD)/initrd.tar
ISO      := $(BUILD)/nirmala.iso
COLS     := $(shell tput cols 2>/dev/null || echo 80)
ROWS     := $(shell tput lines 2>/dev/null || echo 24)

QEMUCON  := -chardev stdio,id=con0,mux=on,signal=off -serial chardev:con0 \
            -object monitor-hmp,id=mon0,chardev=con0
DISK     ?= disk.img
ifndef NODISK
ifeq ($(DISKIF),sata)
QEMUDISK := -drive file=$(DISK),if=none,id=disk0,format=raw \
            -device ide-hd,drive=disk0,bus=ide.0
else ifeq ($(DISKIF),nvme)
QEMUDISK := -drive file=$(DISK),if=none,id=disk0,format=raw \
            -device nvme,drive=disk0,serial=nirmala0
else
QEMUDISK := -drive file=$(DISK),if=none,id=disk0,format=raw \
            -device virtio-blk-pci,drive=disk0,disable-modern=on,disable-legacy=off
endif
DISKDEP  := $(DISK)
endif
QEMUNET  ?= -netdev user,id=net0 -device virtio-net-pci,netdev=net0,disable-modern=on,disable-legacy=off
QEMUFLAGS:= -M q35 -m $(QEMU_MEM) -smp $(QEMU_SMP) -cdrom $(ISO) $(QEMUCON) $(QEMUDISK) $(QEMUNET) \
            -display none -no-reboot -no-shutdown

UCFLAGS  := -std=gnu11 -O$(OPTLEVEL) -Wall -Wextra $(WERRFLAG) -ffreestanding -fno-builtin \
            -fno-stack-protector -fno-pic -fno-pie \
            -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables \
            -Iinclude -Ilib/libc/include -idirafter sys/include -include $(AUTOCONF)
ULDFLAGS := -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack \
            -T lib/libc/user.ld

PROGS    := sbin/init bin/login bin/ls bin/cat bin/echo bin/mkdir bin/rmdir bin/rm bin/cp bin/mv \
            bin/touch bin/wc bin/head bin/tail bin/sort bin/uniq bin/grep bin/tee bin/uname bin/sleep \
            bin/true bin/false bin/pwd bin/clear bin/resize bin/df bin/kill bin/test bin/date bin/ttydemo bin/ptytest bin/unixtest bin/fbtest bin/utest bin/selftest bin/lsblk bin/dd bin/sync bin/gpt bin/fat bin/ping \
            bin/chmod bin/chown bin/id bin/loadkeys bin/reboot bin/swapon bin/mkswap bin/ar
SBASE_REPLACE := ls cat echo mkdir rmdir rm cp mv touch wc head tail sort uniq grep tee uname \
            sleep true false pwd kill test date dd sync chmod chown
SBASE_EXTRA := basename cal chgrp chroot cksum cmp cols comm cut dirname du ed env expand expr \
            find flock fold hostname join link ln logname md5sum mkfifo mknod mktemp nice nl \
            nohup od paste pathchk printenv printf readlink renice rev sed seq setsid sha1sum \
            sha224sum sha256sum sha384sum sha512-224sum sha512-256sum sha512sum split sponge \
            strings tar time tr tsort tty unexpand unlink uudecode uuencode which whoami xargs \
            xinstall yes
SBASE_TOOLS   := $(SBASE_REPLACE) $(SBASE_EXTRA)
ifneq ($(SBASE),)
PROGS := $(filter-out $(addprefix bin/,$(SBASE_REPLACE)),$(PROGS))
SBASE_ROOT := $(addprefix $(BUILD)/rootfs/bin/,$(SBASE_TOOLS))
endif
LIBC_SRC := $(wildcard lib/libc/*.c lib/libdisk/*.c)
LIBC_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(LIBC_SRC))
LIBC_ASM := $(filter-out lib/libc/crt0.S,$(wildcard lib/libc/*.S))
LIBC_OBJ += $(patsubst %.S,$(BUILD)/%.o,$(LIBC_ASM))
LIBC_A   := $(BUILD)/lib/libc/libc.a
CRT0     := $(BUILD)/lib/libc/crt0.o
MPROGS   := bin/nirmake bin/nirld bin/nircc bin/niras bin/install
ALIASES  := bin/sh:bin/dash bin/ksh:bin/oksh bin/make:bin/nirmake bin/ld:bin/nirld bin/[:bin/test bin/poweroff:bin/reboot bin/halt:bin/reboot bin/swapoff:bin/swapon bin/ranlib:bin/ar bin/gunzip:bin/gzip bin/zcat:bin/gzip
PKGCOMMON := common choices
PKGMAIN   := pkg cmd_update cmd_query cmd_resolve cmd_delete cmd_install cmd_extra
PKGOBJ    = $(patsubst %,$(BUILD)/bin/pkg/%.o,$(1))
PKGBINS   := $(BUILD)/rootfs/usr/bin/pkg $(BUILD)/rootfs/usr/bin/pkgparallel \
             $(BUILD)/rootfs/usr/libexec/pkg/pkgbuild $(BUILD)/rootfs/usr/libexec/pkg/pkgadd
DYNFILES := lib/ld-nirmala.so.1 lib/libc.so lib/libdyn.so bin/dyntest
ROOTBINS := $(addprefix $(BUILD)/rootfs/,$(PROGS) $(MPROGS)) $(BUILD)/rootfs/bin/dash $(BUILD)/rootfs/bin/oksh $(BUILD)/rootfs/bin/awk $(BUILD)/rootfs/bin/diff $(BUILD)/rootfs/bin/patch $(BUILD)/rootfs/bin/gzip $(BUILD)/rootfs/bin/curl $(BUILD)/rootfs/bin/cc $(SBASE_ROOT)
ROOTETC  := $(patsubst rootfs/%,$(BUILD)/rootfs/%,$(shell find rootfs -type f)) $(BUILD)/rootfs/usr/share/doc/LICENSE \
            $(BUILD)/rootfs/usr/lib/crt0.o $(BUILD)/rootfs/usr/lib/libc.a \
            $(BUILD)/rootfs/usr/share/examples/hello/hello.o $(BUILD)/rootfs/usr/include/.installed \
            $(BUILD)/rootfs/usr/lib/nircc/include/.installed $(PKGBINS) \
            $(addprefix $(BUILD)/rootfs/,$(DYNFILES))
SYSHDRS  := $(wildcard lib/libc/include/*.h lib/libc/include/sys/*.h lib/libc/include/arpa/*.h lib/libc/include/netinet/*.h include/sys/*.h)

repo: iso
	$(LOG) "REPO" "$(BUILD)/repo"
	$(Q)scripts/mkrepo.sh . $(BUILD) $(BUILD)/repo

.PHONY: repo
.PHONY: all iso run run-gui debug clean distclean limine test test-toolchain disk-reset

all: $(KERNEL) $(INITRD) $(ISO)

config.mk:
	$(LOG) "CP" "$@"
	$(Q)cp config.def.mk $@

config.h: config.mk
	$(LOG) "CONF" "$@"
	$(Q)if [ -f $@ ]; then touch $@; else cp config.def.h $@; fi

$(KERNEL): $(OBJS)
	$(LOG) "LD" "$@"
	$(Q)$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(BUILD)/sys/kern/string.o: CFLAGS += -fno-tree-loop-distribute-patterns

$(BUILD)/%.o: %.c $(AUTOCONF)
	$(LOG) "CC" "$@"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.S $(AUTOCONF)
	$(LOG) "AS" "$@"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/lib/%.o $(BUILD)/bin/%.o $(BUILD)/sbin/%.o: CFLAGS := $(UCFLAGS)

$(LIBC_A): $(LIBC_OBJ)
	$(LOG) "AR" "$@"
	@mkdir -p $(dir $@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^

$(BUILD)/rootfs/bin/dash: scripts/build-dash.sh $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "DASH" "$@"
	@mkdir -p $(dir $@)
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-dash.sh . $(BUILD)/dash >/dev/null
	$(Q)cp $(BUILD)/dash/dash $@

$(BUILD)/rootfs/bin/oksh: scripts/build-oksh.sh $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "OKSH" "$@"
	@mkdir -p $(dir $@)
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-oksh.sh . $(BUILD)/oksh >/dev/null
	$(Q)cp $(BUILD)/oksh/oksh $@

$(BUILD)/rootfs/bin/awk: scripts/build-awk.sh $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "AWK" "$@"
	@mkdir -p $(dir $@)
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-awk.sh . $(BUILD)/awk >/dev/null
	$(Q)cp $(BUILD)/awk/awk $@

$(BUILD)/bearssl/libbearssl.a: scripts/build-bearssl.sh $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "BEARSSL" "$@"
	@mkdir -p $(BUILD)/bearssl
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-bearssl.sh . $(BUILD)/bearssl >/dev/null

$(BUILD)/rootfs/bin/curl: scripts/build-curl.sh scripts/curl/curl_config.h $(BUILD)/bearssl/libbearssl.a $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "CURL" "$@"
	@mkdir -p $(dir $@)
	$(Q)BSSL_A=$(abspath $(BUILD)/bearssl/libbearssl.a) LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-curl.sh . $(BUILD)/curl $(abspath $(BUILD)/bearssl/bearssl) >/dev/null
	$(Q)cp $(BUILD)/curl/curl-bin $@

$(BUILD)/rootfs/bin/gzip: scripts/build-gzip.sh bin/gzip/gzip.c $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "GZIP" "$@"
	@mkdir -p $(dir $@)
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-gzip.sh . $(BUILD)/gzip >/dev/null
	$(Q)cp $(BUILD)/gzip/gzip $@

$(BUILD)/bsdtools/.built: scripts/build-bsdtools.sh scripts/bsd-compat/bsd.h $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "BSDTOOLS" "$(BUILD)/bsdtools"
	@mkdir -p $(BUILD)/bsdtools
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-bsdtools.sh . $(BUILD)/bsdtools >/dev/null
	@touch $@

$(BUILD)/rootfs/bin/diff: $(BUILD)/bsdtools/.built
	@mkdir -p $(dir $@)
	$(Q)cp $(BUILD)/bsdtools/diff.bin $@

$(BUILD)/rootfs/bin/patch: $(BUILD)/bsdtools/.built
	@mkdir -p $(dir $@)
	$(Q)cp $(BUILD)/bsdtools/patch.bin $@

ifneq ($(SBASE),)
$(BUILD)/sbase/.built: scripts/build-sbase.sh $(CRT0) $(LIBC_A) $(wildcard lib/libc/include/*.h)
	$(LOG) "SBASE" "$(BUILD)/sbase"
	@mkdir -p $(BUILD)/sbase
	$(Q)LIBC_A=$(abspath $(LIBC_A)) CRT0=$(abspath $(CRT0)) scripts/build-sbase.sh . $(BUILD)/sbase $(SBASE_TOOLS) >/dev/null
	@touch $@

$(SBASE_ROOT): $(BUILD)/rootfs/bin/%: $(BUILD)/sbase/.built $(AUTOCONF)
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $(BUILD)/sbase/bin/$* $@
endif

define PROG_RULE
$$(BUILD)/rootfs/$(1): $$(BUILD)/$(1)/$(notdir $(1)).o $$(CRT0) $$(LIBC_A) lib/libc/user.ld $$(AUTOCONF)
	$$(LOG) "LD" "$$@"
	@mkdir -p $$(dir $$@)
	$$(Q)$$(LD) $$(ULDFLAGS) -o $$@ $$(CRT0) $$< $$(LIBC_A)
endef
$(foreach p,$(PROGS),$(eval $(call PROG_RULE,$(p))))

define MPROG_RULE
$(1)_OBJ := $$(patsubst %.c,$$(BUILD)/%.o,$$(wildcard $(1)/src/*.c))
$$(BUILD)/rootfs/$(1): $$($(1)_OBJ) $$(CRT0) $$(LIBC_A) lib/libc/user.ld
	$$(LOG) "LD" "$$@"
	@mkdir -p $$(dir $$@)
	$$(Q)$$(LD) $$(ULDFLAGS) -o $$@ $$(CRT0) $$($(1)_OBJ) $$(LIBC_A)
endef
$(foreach p,$(MPROGS),$(eval $(call MPROG_RULE,$(p))))

define PKG_RULE
$$(BUILD)/rootfs/$(1): $$(call PKGOBJ,$(2)) $$(CRT0) $$(LIBC_A) lib/libc/user.ld
	$$(LOG) "LD" "$$@"
	@mkdir -p $$(dir $$@)
	$$(Q)$$(LD) $$(ULDFLAGS) -o $$@ $$(CRT0) $$(call PKGOBJ,$(2)) $$(LIBC_A)
endef
$(eval $(call PKG_RULE,usr/bin/pkg,$(PKGMAIN) $(PKGCOMMON)))
$(eval $(call PKG_RULE,usr/bin/pkgparallel,pkgparallel))
$(eval $(call PKG_RULE,usr/libexec/pkg/pkgbuild,pkgbuild $(PKGCOMMON)))
$(eval $(call PKG_RULE,usr/libexec/pkg/pkgadd,pkgadd $(PKGCOMMON)))
$(addprefix $(BUILD)/bin/pkg/,$(addsuffix .o,$(PKGMAIN) $(PKGCOMMON) pkgparallel pkgbuild pkgadd)): $(wildcard bin/pkg/*.h)
$(addprefix $(BUILD)/bin/pkg/,$(addsuffix .o,$(PKGMAIN) $(PKGCOMMON) pkgparallel pkgbuild pkgadd)): CFLAGS += -Wno-error

$(BUILD)/dyn/.built: scripts/build-dynlibs.sh lib/ld/ld.c $(wildcard tests/dyn/*.c) $(LIBC_SRC) $(CRT0) $(AUTOCONF) $(wildcard lib/libc/include/*.h)
	$(LOG) "DYNLIBS" "$(BUILD)/dyn"
	@mkdir -p $(BUILD)/dyn
	$(Q)scripts/build-dynlibs.sh . $(BUILD)/dyn $(abspath $(AUTOCONF)) $(abspath $(CRT0)) >/dev/null
	@touch $@

$(addprefix $(BUILD)/rootfs/,$(DYNFILES)): $(BUILD)/rootfs/%: $(BUILD)/dyn/.built
	@mkdir -p $(dir $@)
	$(Q)cp $(BUILD)/dyn/$(notdir $@) $@

$(BUILD)/bin/nircc/src/%.o $(BUILD)/bin/niras/src/%.o $(BUILD)/bin/nirld/src/%.o: CFLAGS += -Wno-error
$(BUILD)/bin/nircc/src/%.o $(BUILD)/bin/nircc/driver/driver.o: CFLAGS += -DNIRCC_GCC_COMPAT

$(BUILD)/rootfs/bin/cc: $(BUILD)/bin/nircc/driver/driver.o $(CRT0) $(LIBC_A) lib/libc/user.ld
	$(LOG) "LD" "$@"
	@mkdir -p $(dir $@)
	$(Q)$(LD) $(ULDFLAGS) -o $@ $(CRT0) $< $(LIBC_A)

$(BUILD)/rootfs/usr/lib/nircc/include/.installed: $(wildcard bin/nircc/include/*.h)
	$(LOG) "INST" "$(dir $@)"
	@mkdir -p $(dir $@)
	$(Q)cp bin/nircc/include/stddef.h bin/nircc/include/stdarg.h bin/nircc/include/stdbool.h bin/nircc/include/lim.h \
	    bin/nircc/include/stdalign.h bin/nircc/include/stdnoreturn.h bin/nircc/include/iso646.h bin/nircc/include/uchar.h $(dir $@)
	@touch $@

$(BUILD)/rootfs/usr/lib/crt0.o: $(CRT0)
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $< $@

$(BUILD)/rootfs/usr/lib/libc.a: $(LIBC_A)
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $< $@

$(BUILD)/rootfs/usr/share/examples/hello/hello.o: rootfs/usr/share/examples/hello/hello.c $(AUTOCONF)
	$(LOG) "CC" "$@"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(UCFLAGS) -c $< -o $@

$(BUILD)/rootfs/usr/include/.installed: $(SYSHDRS)
	$(LOG) "INST" "$(dir $@)"
	@mkdir -p $(dir $@)/sys $(dir $@)/arpa $(dir $@)/netinet
	$(Q)cp lib/libc/include/*.h $(dir $@)
	$(Q)cp lib/libc/include/sys/*.h include/sys/*.h $(dir $@)sys/
	$(Q)cp lib/libc/include/arpa/*.h $(dir $@)arpa/
	$(Q)cp lib/libc/include/netinet/*.h $(dir $@)netinet/
	@touch $@

$(BUILD)/rootfs/usr/share/doc/LICENSE: LICENSE
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $< $@

$(BUILD)/rootfs/%: rootfs/%
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $< $@

LIMINE_EFI := $(BUILD)/rootfs/usr/share/limine/BOOTX64.EFI

$(LIMINE_EFI): | limine
	$(LOG) "CP" "$@"
	@mkdir -p $(dir $@)
	$(Q)cp $(LIMINE)/BOOTX64.EFI $@

$(INITRD): $(ROOTBINS) $(ROOTETC) $(LIMINE_EFI)
	$(LOG) "TAR" "$@"
	@for a in $(ALIASES); do cp -f "$(BUILD)/rootfs/$${a#*:}" "$(BUILD)/rootfs/$${a%%:*}"; done
	@chmod 600 "$(BUILD)/rootfs/etc/passwd" 2>/dev/null || true
	@chmod 1777 "$(BUILD)/rootfs/tmp" "$(BUILD)/rootfs/var/tmp"
	$(Q)tar --format=ustar --sort=name --owner=0 --group=0 --numeric-owner \
		-cf $@ -C $(BUILD)/rootfs $(sort $(foreach f,$(PROGS) $(MPROGS) $(DYNFILES) $(patsubst rootfs/%,%,$(shell find rootfs -type f)),$(firstword $(subst /, ,$(f)))))

limine:
	$(LOG) "LIMINE" "$(LIMINE)"
	@test -d $(LIMINE) || { rm -rf $(LIMINE).tmp && mkdir -p $(LIMINE).tmp && \
		curl -fL -o $(LIMINE).tmp/limine.tar.gz \
		https://codeload.github.com/Limine-Bootloader/Limine/tar.gz/refs/heads/$(LIMINE_BRANCH) && \
		tar xzf $(LIMINE).tmp/limine.tar.gz -C $(LIMINE).tmp --strip-components=1 && \
		rm $(LIMINE).tmp/limine.tar.gz && mv $(LIMINE).tmp $(LIMINE); }
	$(Q)$(MAKE) -C $(LIMINE)

iso: $(ISO)

$(ISO): $(KERNEL) $(INITRD) boot/limine.conf $(AUTOCONF) | limine
	$(LOG) "ISO" "$@"
	$(Q)rm -rf $(BUILD)/iso
	$(Q)mkdir -p $(BUILD)/iso/boot/limine $(BUILD)/iso/EFI/BOOT
	$(Q)cp $(KERNEL) $(BUILD)/iso/boot/nirmala
	$(Q)cp $(INITRD) $(BUILD)/iso/boot/initrd.tar
	$(Q)sed -e 's/^timeout:.*/timeout: $(BOOT_TIMEOUT)/' \
	        -e 's|@CMDLINE@|$(CMDLINE)|' \
	        boot/limine.conf > $(BUILD)/iso/boot/limine/limine.conf
	$(Q)cp $(LIMINE)/limine-bios.sys $(LIMINE)/limine-bios-cd.bin \
	   $(LIMINE)/limine-uefi-cd.bin $(BUILD)/iso/boot/limine/
	$(Q)cp $(LIMINE)/BOOTX64.EFI $(BUILD)/iso/EFI/BOOT/
	$(Q)xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table -hfsplus \
		-apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		$(BUILD)/iso -o $@
	$(Q)$(LIMINE)/limine bios-install $@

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

clean:
	$(LOG) "CLEAN" "$(BUILD)"
	$(Q)rm -rf $(BUILD)

distclean: clean
	$(LOG) "CLEAN" "$(LIMINE)"
	$(Q)rm -rf $(LIMINE)

-include $(OBJS:.o=.d) $(LIBC_OBJ:.o=.d)

HOSTCC    ?= gcc
HOSTFLAGS := -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wno-array-bounds -Wno-unused-parameter -Iinclude -Isys/include -Isys/arch/amd64/include

test: $(KERNEL) $(INITRD)
	$(LOG) "TEST" "mkroot_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) -idirafter lib/libc/include -DLEMON_HOST_TEST tests/mkroot_test.c bin/install/src/mkroot.c \
		sys/fs/lemon_core.c lib/libdisk/gpt.c -o $(BUILD)/mkroot_test
	$(Q)$(BUILD)/mkroot_test
	$(LOG) "TEST" "lemon_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) -DLEMON_HOST_TEST tests/lemon_test.c sys/fs/lemon_core.c -o $(BUILD)/lemon_test
	$(Q)$(BUILD)/lemon_test
	$(LOG) "TEST" "vfs_test"
	$(Q)$(HOSTCC) $(HOSTFLAGS) -DLEMON_HOST_TEST=0 tests/vfs_test.c sys/fs/vfs.c sys/fs/lemonfs.c sys/fs/lemon_core.c \
