#!/bin/bash
set -e
SRC=$(cd "${1:-$PWD}" && pwd)
OUT=$(mkdir -p "${2:-/tmp/nirmala-curl}" && cd "${2:-/tmp/nirmala-curl}" && pwd)
BSSL=${3:?path to the bearssl tree}
VER=8.11.1
SUM=a889ac9dbba3644271bd9d1302b5c22a088893719b72be3487bc3d401e5c4e80
if [ ! -f "$OUT/curl/.pin-$VER" ]; then
    rm -rf "$OUT/curl"
    mkdir -p "$OUT/curl"
    curl -fL -o "$OUT/curl.tgz" "https://github.com/curl/curl/releases/download/curl-${VER//./_}/curl-$VER.tar.gz"
    echo "$SUM  $OUT/curl.tgz" | sha256sum -c - >/dev/null
    tar xzf "$OUT/curl.tgz" -C "$OUT/curl" --strip-components=1
    touch "$OUT/curl/.pin-$VER"
fi
cp "$SRC/scripts/curl/curl_config.h" "$OUT/curl/lib/curl_config.h"
CF="-std=gnu11 -O2 -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -m64 -nostdinc -I$(gcc -print-file-name=include) -I$OUT/curl/include -I$OUT/curl/lib -I$OUT/curl/src -I$BSSL/inc -I$SRC/lib/libc/include -I$SRC/include -idirafter $SRC/sys/include -D_DEFAULT_SOURCE -include sys/types.h -include sys/select.h -include sys/socket.h -include fcntl.h -include unistd.h -DHAVE_CONFIG_H -DCURL_STATICLIB -w -Wno-error=implicit-function-declaration -Daccept(...)=-1"
LDF="-m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -z noexecstack --gc-sections -s -T $SRC/lib/libc/user.ld"
cat > "$OUT/lst.mk" <<MK
top_srcdir=.
include lib/Makefile.inc
include src/Makefile.inc
libsrc:
	@echo \$(CSOURCES)
toolsrc:
	@echo \$(CURL_CFILES)
curlxsrc:
	@echo \$(CURLX_CFILES)
MK
cd "$OUT/curl"
python3 - <<'PY'
p = "lib/vtls/bearssl.c"
s = open(p).read()
old = """    br_prng_seeder seeder;

    br_hmac_drbg_init(&ctx, &br_sha256_vtable, NULL, 0);
    seeder = br_prng_seeder_system(NULL);
    if(!seeder || !seeder(&ctx.vtable))
      return CURLE_FAILED_INIT;
"""
new = """    unsigned char seedbuf[32];
    int sfd = open("/dev/urandom", O_RDONLY);

    if(sfd < 0 || read(sfd, seedbuf, sizeof(seedbuf)) != (ssize_t)sizeof(seedbuf)) {
      if(sfd >= 0)
        close(sfd);
      return CURLE_FAILED_INIT;
    }
    close(sfd);
    br_hmac_drbg_init(&ctx, &br_sha256_vtable, seedbuf, sizeof(seedbuf));
"""
if old in s:
    open(p, "w").write(s.replace(old, new))
PY
rm -rf "$OUT/obj"
mkdir -p "$OUT/obj"
for f in $(make -s -f "$OUT/lst.mk" libsrc); do echo "lib/$f"; done | grep -vE "asyn-ares|c-hyper|krb5|curl_gssapi|gsasl|spnego|_sspi|win32|dllmain|amigaos|macos|ldap|rtmp|libssh|wolfssh|msh3|ngtcp2|osslq|quiche|gtls|mbedtls|openssl|rustls|schannel|sectransp|wolfssl|psl\.c|curl_multibyte" > "$OUT/libsrcs.txt"
for f in $(make -s -f "$OUT/lst.mk" toolsrc); do echo "src/$f"; done | grep -vE "doswin|vms|xattr" > "$OUT/toolsrcs.txt"
for f in $(make -s -f "$OUT/lst.mk" curlxsrc); do echo "src/$f"; done | grep -vE "multibyte|win32" > "$OUT/curlxsrcs.txt"
export OUT CFL="$CF -DBUILDING_LIBCURL" CFT="$CF" CFX="$CF -DCURL_STATICLIB"
xargs -P "$(nproc)" -I{} bash -c 'f=$1; o=${f//\//_}; gcc $CFL -c "$f" -o "$OUT/obj/${o%.c}.o"' _ {} < "$OUT/libsrcs.txt"
xargs -P "$(nproc)" -I{} bash -c 'f=$1; o=${f//\//_}; gcc $CFT -c "$f" -o "$OUT/obj/${o%.c}.o"' _ {} < "$OUT/toolsrcs.txt"
xargs -P "$(nproc)" -I{} bash -c 'f=$1; gcc $CFX -c "$f" -o "$OUT/obj/x_$(basename "$f" .c).o"' _ {} < "$OUT/curlxsrcs.txt"
ld $LDF --allow-multiple-definition -o "$OUT/curl-bin" "$CRT0" "$OUT"/obj/*.o "$BSSL_A" "$LIBC_A"
