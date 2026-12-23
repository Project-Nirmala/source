pkgname=xz
pkgver=5.8.1
pkgrel=1
pkgdesc="xz, unxz, xzcat and liblzma (static) built from source"
depends="devel"
source="https://github.com/tukaani-project/xz/releases/download/v5.8.1/xz-5.8.1.tar.gz"
sha256="507825b599356c10dca1cd720c9d0d0c9d5400b9de300af00e4d1ea150795543"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/xz-5.8.1"
    cat > config.h <<'EOF'
#define ASSUME_RAM 128
#define HAVE_CHECK_CRC32 1
#define HAVE_CHECK_CRC64 1
#define HAVE_CHECK_SHA256 1
#define HAVE_DECODERS 1
#define HAVE_DECODER_ARM 1
#define HAVE_DECODER_ARM64 1
#define HAVE_DECODER_ARMTHUMB 1
#define HAVE_DECODER_DELTA 1
#define HAVE_DECODER_IA64 1
#define HAVE_DECODER_LZMA1 1
#define HAVE_DECODER_LZMA2 1
#define HAVE_DECODER_POWERPC 1
#define HAVE_DECODER_RISCV 1
#define HAVE_DECODER_SPARC 1
#define HAVE_DECODER_X86 1
#define HAVE_ENCODERS 1
#define HAVE_ENCODER_ARM 1
#define HAVE_ENCODER_ARM64 1
#define HAVE_ENCODER_ARMTHUMB 1
#define HAVE_ENCODER_DELTA 1
#define HAVE_ENCODER_IA64 1
#define HAVE_ENCODER_LZMA1 1
#define HAVE_ENCODER_LZMA2 1
#define HAVE_ENCODER_POWERPC 1
#define HAVE_ENCODER_RISCV 1
#define HAVE_ENCODER_SPARC 1
#define HAVE_ENCODER_X86 1
#define HAVE_FUTIMENS 1
#define HAVE_GETOPT_H 1
#define HAVE_GETOPT_LONG 1
#define HAVE_INTTYPES_H 1
#define HAVE_MF_BT2 1
#define HAVE_MF_BT3 1
#define HAVE_MF_BT4 1
#define HAVE_MF_HC3 1
#define HAVE_MF_HC4 1
#define HAVE_SMALL 1
#define HAVE_STDBOOL_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_STRUCT_STAT_ST_ATIM_TV_NSEC 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UINTPTR_T 1
#define HAVE_UNISTD_H 1
#define HAVE__BOOL 1
#define NDEBUG 1
#define PACKAGE_BUGREPORT "xz@tukaani.org"
#define PACKAGE_NAME "XZ Utils"
#define PACKAGE_URL "https://tukaani.org/xz/"
#define SIZEOF_SIZE_T 8
#define STDC_HEADERS 1
#define TUKLIB_FAST_UNALIGNED_ACCESS 1
EOF
    INC="-I. -Isrc/common -Isrc/liblzma/api -Isrc/liblzma/common -Isrc/liblzma/check -Isrc/liblzma/lz -Isrc/liblzma/rangecoder -Isrc/liblzma/lzma -Isrc/liblzma/delta -Isrc/liblzma/simple"
    DEFS="-O2 -DHAVE_CONFIG_H -DLZMA_API_STATIC -Dalarm(x)=0 $INC"
    mkdir -p obj
    OBJS=
    SRCS=
    for f in check/check check/crc32_small check/crc64_small check/sha256 \
        common/alone_decoder common/alone_encoder common/auto_decoder common/block_buffer_decoder \
        common/block_buffer_encoder common/block_decoder common/block_encoder common/block_header_decoder \
        common/block_header_encoder common/block_util common/common common/easy_buffer_encoder \
        common/easy_decoder_memusage common/easy_encoder common/easy_encoder_memusage common/easy_preset \
        common/file_info common/filter_buffer_decoder common/filter_buffer_encoder common/filter_common \
        common/filter_decoder common/filter_encoder common/filter_flags_decoder common/filter_flags_encoder \
        common/hardware_physmem common/index common/index_decoder common/index_encoder common/index_hash \
        common/stream_buffer_decoder common/stream_buffer_encoder common/stream_decoder common/stream_encoder \
        common/stream_flags_common common/stream_flags_decoder common/stream_flags_encoder \
        common/string_conversion common/vli_decoder common/vli_encoder common/vli_size \
        delta/delta_common delta/delta_decoder delta/delta_encoder \
        lz/lz_decoder lz/lz_encoder lz/lz_encoder_mf \
        lzma/lzma2_decoder lzma/lzma2_encoder lzma/lzma_decoder lzma/lzma_encoder \
        lzma/lzma_encoder_optimum_fast lzma/lzma_encoder_optimum_normal lzma/lzma_encoder_presets \
        rangecoder/price_table \
        simple/arm simple/arm64 simple/armthumb simple/ia64 simple/powerpc simple/riscv \
        simple/simple_coder simple/simple_decoder simple/simple_encoder simple/sparc simple/x86; do
        o=obj/lzma_$(echo "$f" | tr / _).o
        SRCS="$SRCS src/liblzma/$f.c:$o"
        OBJS="$OBJS $o"
    done
    SRCS="$SRCS src/common/tuklib_physmem.c:obj/tuklib_physmem.o"
    OBJS="$OBJS obj/tuklib_physmem.o"
    pcc "$DEFS" $SRCS
    rm -f liblzma.a
    ar rcs liblzma.a $OBJS

    XOBJS=
    XSRCS=
    for f in tuklib_exit tuklib_mbstr_fw tuklib_mbstr_nonprint tuklib_mbstr_width tuklib_mbstr_wrap \
        tuklib_open_stdxxx tuklib_progname; do
        XSRCS="$XSRCS src/common/$f.c:obj/$f.o"
        XOBJS="$XOBJS obj/$f.o"
    done
    for f in args coder file_io hardware list main message mytime options sandbox signals suffix util; do
        XSRCS="$XSRCS src/xz/$f.c:obj/xz_$f.o"
        XOBJS="$XOBJS obj/xz_$f.o"
    done
    pcc "$DEFS" $XSRCS
    cc -o xz $XOBJS liblzma.a
}

package() {
    cd "$srcdir/xz-5.8.1"
    mkdir -p "$pkgdir/bin" "$pkgdir/usr/lib" "$pkgdir/usr/include"
    cp xz "$pkgdir/bin/xz"
    chmod 755 "$pkgdir/bin/xz"
    for n in unxz xzcat lzma unlzma lzcat; do
        ln -s xz "$pkgdir/bin/$n"
    done
    cp liblzma.a "$pkgdir/usr/lib/liblzma.a"
    cp src/liblzma/api/lzma.h "$pkgdir/usr/include/"
    cp -r src/liblzma/api/lzma "$pkgdir/usr/include/"
}
