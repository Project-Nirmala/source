#!/bin/sh
set -e

die() {
    echo "iso.sh: $*" >&2
    exit 1
}

[ $# -eq 7 ] || die "usage: iso.sh OUTPUT KERNEL INITRD LIMINE_DIR WORK_DIR TIMEOUT CMDLINE"
out=$1
kernel=$2
initrd=$3
limine=$4
root=$5
timeout=$6
cmdline=$7

bios=boot/limine/limine-bios-cd.bin
uefi=boot/limine/limine-uefi-cd.bin

tool=$ISO_TOOL
if [ -z "$tool" ]; then
    for t in makefs xorriso genisoimage mkisofs; do
        if command -v "$t" >/dev/null 2>&1; then
            tool=$t
            break
        fi
    done
fi
[ -n "$tool" ] || die "no ISO tool found, install makefs, xorriso, genisoimage or mkisofs"
command -v "$tool" >/dev/null 2>&1 || die "$tool: not found"

rm -rf "$root" "$out"
mkdir -p "$root/boot/limine" "$root/EFI/BOOT"
cp "$kernel" "$root/boot/nirmala"
cp "$initrd" "$root/boot/initrd.tar"
sed -e "s/^timeout:.*/timeout: $timeout/" -e "s|@CMDLINE@|$cmdline|" \
    boot/limine.conf > "$root/boot/limine/limine.conf"
cp "$limine/limine-bios.sys" "$limine/limine-bios-cd.bin" \
    "$limine/limine-uefi-cd.bin" "$root/boot/limine/"
cp "$limine/BOOTX64.EFI" "$root/EFI/BOOT/"

run_makefs() {
    "$tool" -t cd9660 -o rockridge \
        -o "bootimage=i386;$root/$bios" -o no-emul-boot -o boot-info-table \
        "$@" "$out" "$root"
}

case ${tool##*/} in
    makefs)
        if ! run_makefs -o "bootimage=i386;$root/$uefi" -o no-emul-boot \
            -o platformid=efi >/dev/null 2>&1; then
            rm -f "$out"
            run_makefs >/dev/null
            echo "iso.sh: warning: this makefs has no EFI support, the image boots on BIOS only" >&2
        fi
        ;;
    xorriso)
        "$tool" -as mkisofs -R -r -J -b "$bios" \
            -no-emul-boot -boot-load-size 4 -boot-info-table -hfsplus \
            -apm-block-size 2048 --efi-boot "$uefi" \
            -efi-boot-part --efi-boot-image --protective-msdos-label \
            "$root" -o "$out"
        ;;
    genisoimage|mkisofs)
        run_mkisofs() {
            "$tool" -quiet -R -r -J -b "$bios" -c boot/limine/boot.cat \
                -no-emul-boot -boot-load-size 4 -boot-info-table \
                "$@" -o "$out" "$root"
        }
        if ! run_mkisofs -eltorito-alt-boot -eltorito-platform efi \
            -eltorito-boot "$uefi" -no-emul-boot >/dev/null 2>&1; then
            rm -f "$out"
            run_mkisofs
            echo "iso.sh: warning: $tool has no EFI platform support, the image boots on BIOS only" >&2
        fi
        ;;
    *)
        die "$tool: unsupported ISO tool"
        ;;
esac

"$limine/limine" bios-install "$out"
