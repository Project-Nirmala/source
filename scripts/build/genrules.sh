#!/bin/sh
set -e
LC_ALL=C
export LC_ALL

PROGS="sbin/init bin/login bin/ls bin/cat bin/echo bin/mkdir bin/rmdir bin/rm bin/cp bin/mv bin/touch bin/wc bin/head bin/tail bin/sort bin/uniq bin/grep bin/tee bin/uname bin/sleep bin/true bin/false bin/pwd bin/ptytest bin/fbtest bin/lsblk bin/dd bin/sync bin/gpt bin/fat bin/ping bin/ar bin/clear bin/resize bin/df bin/kill bin/test bin/date bin/reboot bin/id bin/chmod bin/chown bin/loadkeys bin/ttydemo bin/utest bin/selftest bin/swapon bin/mkswap bin/unixtest"
MPROGS="bin/nirmake bin/nirld bin/nircc bin/niras bin/install"
ARCH=amd64

SBASE_REPLACE="ls cat echo mkdir rmdir rm cp mv touch wc head tail sort uniq grep tee uname sleep true false pwd kill test date dd sync chmod chown"
SBASE_EXTRA="basename cal chgrp chroot cksum cmp cols comm cut dirname du ed env expand expr find flock fold hostname join link ln logname md5sum mkfifo mknod mktemp nice nl nohup od paste pathchk printenv printf readlink renice rev sed seq setsid sha1sum sha224sum sha256sum sha384sum sha512-224sum sha512-256sum sha512sum split sponge strings tar time tr tsort tty unexpand unlink uudecode uuencode which whoami xargs xinstall yes"
SBASE=${SBASE-$(sed -n 's/^SBASE *?*= *//p' config.mk 2>/dev/null | head -n 1)}
if [ -n "$SBASE" ]; then
	keep=
	for p in $PROGS; do
		case " $SBASE_REPLACE " in
		*" ${p#bin/} "*) ;;
		*) keep="$keep $p" ;;
		esac
	done
	PROGS=$keep
fi

OUT=build/rules.mk
HDR=build/rules.hdr
BODY=build/rules.body
mkdir -p build
: > "$HDR"
: > "$BODY"

add() {
	printf "$@" >> "$BODY"
}

uobj() {
	UOBJ=build/${1%.c}.o
	lhdr=
	for h in "${1%/*}"/*.h; do
		[ -f "$h" ] && lhdr="$lhdr $h"
	done
	add '%s: %s $(AUTOCONF) $(UHDRS)%s\n\t$(LOG) "CC" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(CC) $(UCFLAGS)%s -c %s -o $@\n\n' "$UOBJ" "$1" "$lhdr" "${UOBJ%/*}" "$2" "$1"
}

KOBJS=
for f in sys/kern/*.c sys/vm/*.c sys/fs/*.c sys/dev/*.c sys/net/*.c sys/arch/$ARCH/*.c; do
	if [ ! -f "$f" ]; then
		continue
	fi
	o=build/${f%.c}.o
	extra=
	if [ "$f" = sys/kern/string.c ]; then
		extra=' -fno-tree-loop-distribute-patterns'
	fi
	KOBJS="$KOBJS $o"
	add '%s: %s $(AUTOCONF) $(KHDRS)\n\t$(LOG) "CC" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(CC) $(CFLAGS)%s -c %s -o $@\n\n' "$o" "$f" "${o%/*}" "$extra" "$f"
done
for f in sys/arch/$ARCH/*.S; do
	if [ ! -f "$f" ]; then
		continue
	fi
	o=build/${f%.S}.o
	KOBJS="$KOBJS $o"
	add '%s: %s $(AUTOCONF)\n\t$(LOG) "AS" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(CC) $(ASFLAGS) -c %s -o $@\n\n' "$o" "$f" "${o%/*}" "$f"
done

add '%s: %s $(AUTOCONF)\n\t$(LOG) "AS" "$@"\n\t@mkdir -p build/lib/libc/\n\t$(Q)$(CC) $(ASFLAGS) -c %s -o $@\n\n' build/lib/libc/crt0.o lib/libc/crt0.S lib/libc/crt0.S

LIBC_OBJ=
for f in lib/libc/*.c lib/libdisk/*.c; do
	if [ ! -f "$f" ]; then
		continue
	fi
	uobj "$f"
	LIBC_OBJ="$LIBC_OBJ $UOBJ"
done
for s in lib/libc/*.S; do
    [ "$s" = lib/libc/crt0.S ] && continue
    [ -f "$s" ] || continue
    o=build/${s%.S}.o
    add '%s: %s $(AUTOCONF)\n\t$(LOG) "AS" "$@"\n\t@mkdir -p build/lib/libc/\n\t$(Q)$(CC) $(ASFLAGS) -c %s -o $@\n\n' "$o" "$s" "$s"
    LIBC_OBJ="$LIBC_OBJ $o"
done
add '$(LIBC_A):%s\n\t$(LOG) "AR" "$@"\n\t@mkdir -p build/lib/libc/\n\t$(Q)rm -f $@\n\t$(Q)$(AR) rcs $@%s\n\n' "$LIBC_OBJ" "$LIBC_OBJ"

ROOTBINS=
for p in $PROGS; do
	n=${p##*/}
	uobj "$p/$n.c"
	t=build/rootfs/$p
	ROOTBINS="$ROOTBINS $t"
	add '%s: %s $(CRT0) $(LIBC_A) lib/libc/user.ld\n\t$(LOG) "LD" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(LD) $(ULDFLAGS) -o $@ $(CRT0) %s $(LIBC_A)\n\n' "$t" "$UOBJ" "${t%/*}" "$UOBJ"
done
for p in $MPROGS; do
	mobj=
	for f in $p/src/*.c; do
		if [ ! -f "$f" ]; then
			continue
		fi
		case $p in
		bin/nircc) x=' -Wno-error -DNIRCC_GCC_COMPAT' ;;
		bin/niras|bin/nirld) x=' -Wno-error' ;;
		*) x= ;;
		esac
		uobj "$f" "$x"
		mobj="$mobj $UOBJ"
	done
	t=build/rootfs/$p
	ROOTBINS="$ROOTBINS $t"
	add '%s:%s $(CRT0) $(LIBC_A) lib/libc/user.ld\n\t$(LOG) "LD" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(LD) $(ULDFLAGS) -o $@ $(CRT0)%s $(LIBC_A)\n\n' "$t" "$mobj" "${t%/*}" "$mobj"
done
uobj bin/nircc/driver/driver.c ' -DNIRCC_GCC_COMPAT'
t=build/rootfs/bin/cc
ROOTBINS="$ROOTBINS $t"
add '%s: %s $(CRT0) $(LIBC_A) lib/libc/user.ld\n\t$(LOG) "LD" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(LD) $(ULDFLAGS) -o $@ $(CRT0) %s $(LIBC_A)\n\n' "$t" "$UOBJ" "${t%/*}" "$UOBJ"

pkg() {
	t=build/rootfs/$1
	shift
	pobj=
	for n in "$@"; do
		o=build/bin/pkg/$n.o
		case " $PKGOBJS " in
		*" $o "*) ;;
		*)
			uobj "bin/pkg/$n.c" ' -Wno-error'
			PKGOBJS="$PKGOBJS $o"
			;;
		esac
		pobj="$pobj $o"
	done
	ROOTBINS="$ROOTBINS $t"
	add '%s:%s $(CRT0) $(LIBC_A) lib/libc/user.ld\n\t$(LOG) "LD" "$@"\n\t@mkdir -p %s/\n\t$(Q)$(LD) $(ULDFLAGS) -o $@ $(CRT0)%s $(LIBC_A)\n\n' "$t" "$pobj" "${t%/*}" "$pobj"
}

PKGOBJS=
pkg usr/bin/pkg pkg cmd_update cmd_query cmd_resolve cmd_delete cmd_install cmd_extra common choices
pkg usr/bin/pkgparallel pkgparallel
pkg usr/libexec/pkg/pkgbuild pkgbuild common choices
pkg usr/libexec/pkg/pkgadd pkgadd common choices

LDEPS="\$(CRT0) \$(LIBC_A)"
for h in lib/libc/include/*.h; do
	LDEPS="$LDEPS $h"
done
ENV='LIBC_A="$$PWD/$(LIBC_A)" CRT0="$$PWD/$(CRT0)"'

stamp() {
	add 'build/%s/.built: scripts/build/build-%s.sh %s\n\t$(LOG) "BUILD" "build/%s"\n\t@mkdir -p build/%s\n\t$(Q)%s scripts/build/build-%s.sh . build/%s %s >/dev/null\n\t@touch $@\n\n' "$1" "$1" "$LDEPS $2" "$1" "$1" "$ENV" "$1" "$1" "$3"
}

take() {
	t=build/rootfs/$1
	ROOTBINS="$ROOTBINS $t"
	add '%s: %s\n\t$(LOG) "CP" "$@"\n\t@mkdir -p %s/\n\t$(Q)cp %s $@\n\n' "$t" "$2" "${t%/*}" "${3:-$2}"
}

stamp dash
take bin/dash build/dash/.built build/dash/dash
stamp oksh
take bin/oksh build/oksh/.built build/oksh/oksh
stamp awk
take bin/awk build/awk/.built build/awk/awk
stamp gzip bin/gzip/gzip.c
take bin/gzip build/gzip/.built build/gzip/gzip
stamp bearssl
stamp curl "scripts/patches/curl/curl_config.h build/bearssl/.built" '"$$PWD/build/bearssl/bearssl"'
ENV_CURL='BSSL_A="$$PWD/build/bearssl/libbearssl.a"'
sed "s|\$(Q)\(.*scripts/build/build-curl.sh\)|\$(Q)$ENV_CURL \1|" "$BODY" > "$BODY.tmp"
mv "$BODY.tmp" "$BODY"
take bin/curl build/curl/.built build/curl/curl-bin
stamp bsdtools scripts/patches/bsd-compat/bsd.h
take bin/diff build/bsdtools/.built build/bsdtools/diff.bin
take bin/patch build/bsdtools/.built build/bsdtools/patch.bin
if [ -n "$SBASE" ]; then
	stamp sbase "" "$SBASE_REPLACE $SBASE_EXTRA"
	for n in $SBASE_REPLACE $SBASE_EXTRA; do
		take "bin/$n" build/sbase/.built "build/sbase/bin/$n"
	done
fi

DYNDEPS="lib/ld/ld.c $(echo tests/dyn/*.c)"
add 'build/dyn/.built: scripts/build/build-dynlibs.sh %s $(LIBC_OBJ) $(CRT0) $(AUTOCONF)\n\t$(LOG) "BUILD" "build/dyn"\n\t@mkdir -p build/dyn\n\t$(Q)scripts/build/build-dynlibs.sh . build/dyn "$$PWD/$(AUTOCONF)" "$$PWD/$(CRT0)" >/dev/null\n\t@touch $@\n\n' "$DYNDEPS"
for f in lib/ld-nirmala.so.1 lib/libc.so lib/libdyn.so bin/dyntest; do
	take "$f" build/dyn/.built "build/dyn/${f##*/}"
done

RFILES=$(find rootfs -type f | sort)
ROOTCOPY=
for f in $RFILES; do
	t=build/$f
	ROOTCOPY="$ROOTCOPY $t"
	add '%s: %s\n\t$(LOG) "CP" "$@"\n\t@mkdir -p %s/\n\t$(Q)cp %s $@\n\n' "$t" "$f" "${t%/*}" "$f"
done

SYSHDRS=
for f in lib/libc/include/*.h lib/libc/include/sys/*.h lib/libc/include/arpa/*.h lib/libc/include/netinet/*.h include/sys/*.h; do
	if [ -f "$f" ]; then
		SYSHDRS="$SYSHDRS $f"
	fi
done
NIRCCHDRS=
for f in bin/nircc/include/*.h; do
	if [ -f "$f" ]; then
		NIRCCHDRS="$NIRCCHDRS $f"
	fi
done

TARDIRS=$( { for p in $ROOTBINS; do g=${p#build/rootfs/}; echo "${g%%/*}"; done; for f in $RFILES; do g=${f#rootfs/}; echo "${g%%/*}"; done; } | sort -u | tr '\n' ' ')

{
	printf 'KHDRS =%s\n' "$(find include sys -name '*.h' | sort | tr '\n' ' ' | sed 's/^/ /')"
	printf 'UHDRS =%s\n' "$(find include lib/libc/include lib/libdisk sys/include -name '*.h' | sort | tr '\n' ' ' | sed 's/^/ /')"
	printf 'OBJS =%s\n' "$KOBJS"
	printf 'LIBC_OBJ =%s\n' "$LIBC_OBJ"
	printf 'ROOTBINS =%s\n' "$ROOTBINS"
	printf 'ROOTCOPY =%s\n' "$ROOTCOPY"
	printf 'SYSHDRS =%s\n' "$SYSHDRS"
	printf 'NIRCCHDRS =%s\n' "$NIRCCHDRS"
	printf 'TARDIRS = %s\n' "$TARDIRS"
	printf '\n'
	cat "$BODY"
} > "$OUT"
rm -f "$HDR" "$BODY"
