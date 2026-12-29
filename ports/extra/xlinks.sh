pkgname=xlinks
pkgver=2.8
pkgrel=1
pkgdesc="Links web browser with X11 graphics"
depends="devel zlib bzip2 bearssl libpng xorgproto libx11 libxcb libxau libxdmcp xorg-server"
source="https://github.com/wcizmowski/links/archive/fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1.tar.gz"
sha256="200798953b63399da8f48c3ecd7663d17fcc80802d929502de0523690dfebdef"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

# Links' own Makefile.am always builds every one of these .c files
# unconditionally and relies on per-platform/per-feature #ifdef guards
# inside each file; files for platforms we are not targeting (BeOS,
# HP-UX, VMS, DJGPP/DOS, OS/2 pmshell) and features we are leaving off
# (JS, JPEG/TIFF) compile down to empty
# translation units. No autotools/meson/configure is run: config.h
# below is a hand-written stand-in for what `configure` would have
# produced, sized for Nirmala's libc (verified against its headers:
# getaddrinfo, sigprocmask/sigfillset, strerror, nl_langinfo, etc. are
# all present) and tested by compiling this exact file set and config
# on a reference toolchain before being committed here.
build() {
    cd "$srcdir/links-fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1"
    cat > config.h << 'EOF'
#define PACKAGE "links"
#define VERSION "2.8"
#define HAVE_STDLIB_H_X 1
#define HAVE_SOCKLEN_T 1
#define HAVE_VOLATILE 1
#define HAVE_ERRNO 1
#define C_LITTLE_ENDIAN 1
#define RENAME_OVER_EXISTING_FILES 1
#define HAVE_SIGSETJMP 1
#define HAVE_POW 1
#define HAVE_GETADDRINFO 1
#define HAVE_FREEADDRINFO 1
#define SUPPORT_IPV6 1
#define DEBUGLEVEL 0
#define HAVE_ZLIB_H 1
#define HAVE_ZLIB 1
#define HAVE_LIBZ 1
#define HAVE_BZLIB_H 1
#define HAVE_BZIP2 1
#define HAVE_LIBBZ2 1
#define HAVE_UNISTD_H 1
#define HAVE_FCNTL_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_TERMIOS_H 1
#define HAVE_DIRENT_H 1
#define HAVE_PWD_H 1
#define HAVE_GRP_H 1
#define HAVE_LANGINFO_H 1
#define HAVE_LIMITS_H 1
#define HAVE_ARPA_INET_H 1
#define HAVE_STRING_H 1
#define HAVE_ALLOCA_H 1
#define HAVE_STRCASECMP 1
#define HAVE_STRNCASECMP 1
#define HAVE_NL_LANGINFO 1
#define HAVE_SETLOCALE 1
#define HAVE_GETPAGESIZE 1
#define HAVE_GETRLIMIT 1
#define HAVE_SETRLIMIT 1
#define HAVE_SIGACTION 1
#define HAVE_SIGPROCMASK 1
#define HAVE_SIGFILLSET 1
#define HAVE_MKDIR 1
#define HAVE_UTIME 1
#define HAVE_UTIMES 1
#define HAVE_STRFTIME 1
#define HAVE_GETCWD 1
#define HAVE_GETTIMEOFDAY 1
#define HAVE_INET_NTOP 1
#define HAVE_INET_PTON 1
#define HAVE_STRERROR 1
#define HAVE_RAISE 1
#define HAVE_STRTOL 1
#define HAVE_STRTOUL 1
#define HAVE_STRTOD 1
#define HAVE_MEMCPY 1
#define HAVE_MEMMOVE 1
#define HAVE_MEMSET 1
#define HAVE_MEMCMP 1
#define HAVE_STRLEN 1
#define HAVE_STRCMP 1
#define HAVE_STRNCMP 1
#define HAVE_STRCHR 1
#define HAVE_STRSTR 1
#define HAVE_STRCPY 1
#define HAVE_STRRCHR 1
#define HAVE_MEMCHR 1
#define HAVE_STRCSPN 1
#define HAVE_STRDUP 1
#define HAVE_SSL 1
#define HAVE_OPENSSL 1
#define SIZEOF_UNSIGNED_CHAR 1
#define SIZEOF_UNSIGNED_SHORT 2
#define SIZEOF_UNSIGNED 4
#define SIZEOF_UNSIGNED_LONG 8
#define G 1
#define GRDRV_X 1
#define HAVE_PNG_H 1
#define HAVE_LIBPNG 1
#define HAVE_PNG_CREATE_INFO_STRUCT 1
#define HAVE_PNG_GET_BIT_DEPTH 1
#define HAVE_PNG_GET_COLOR_TYPE 1
#define HAVE_PNG_GET_GAMA 1
#define HAVE_PNG_GET_IMAGE_HEIGHT 1
#define HAVE_PNG_GET_IMAGE_WIDTH 1
#define HAVE_PNG_GET_LIBPNG_VER 1
#define HAVE_PNG_GET_SRGB 1
#define HAVE_PNG_GET_VALID 1
#define HAVE_PNG_SET_RGB_TO_GRAY 1
#define HAVE_PNG_SET_STRIP_ALPHA 1
#define HAVE_X11_X_H 1
#define HAVE_X11_XLIB_H 1
#define HAVE_X11_XUTIL_H 1
#define HAVE_X11_XATOM_H 1
#define HAVE_X11_KEYSYMDEF_H 1
#define HAVE_XOPENDISPLAY 1
EOF
    mkdir -p openssl
    cat > openssl/ssl.h << 'EOF'
#ifndef NIR_OPENSSL_SSL_H
#define NIR_OPENSSL_SSL_H

typedef struct ssl_st {
    long options;
    int fd;
    int error;
    int pending;
    void *impl;
} SSL;
typedef struct ssl_ctx_st SSL_CTX;
typedef struct ssl_method_st SSL_METHOD;

#define SSL_ERROR_NONE 0
#define SSL_ERROR_SSL 1
#define SSL_ERROR_WANT_READ 2
#define SSL_ERROR_WANT_WRITE 3
#define SSL_ERROR_SYSCALL 5
#define SSL_OP_ALL 0L
#define SSL_OP_NO_TLSv1 1L
#define SSLEAY_VERSION 0

const SSL_METHOD *SSLv23_client_method(void);
SSL_CTX *SSL_CTX_new(const SSL_METHOD *method);
void SSL_CTX_free(SSL_CTX *ctx);
long SSL_CTX_set_options(SSL_CTX *ctx, long options);
int SSL_CTX_set_default_verify_paths(SSL_CTX *ctx);
int SSLeay_add_ssl_algorithms(void);
const char *SSLeay_version(int type);
SSL *SSL_new(SSL_CTX *ctx);
void SSL_free(SSL *ssl);
int SSL_set_fd(SSL *ssl, int fd);
void nir_ssl_set_host(SSL *ssl, const char *host);
int SSL_connect(SSL *ssl);
int SSL_read(SSL *ssl, void *buf, int len);
int SSL_write(SSL *ssl, const void *buf, int len);
int SSL_get_error(const SSL *ssl, int ret);
int SSL_get_cipher_bits(const SSL *ssl, int *alg_bits);
const char *SSL_get_cipher_name(const SSL *ssl);
const char *SSL_get_cipher_version(const SSL *ssl);

#endif
EOF
    cat > openssl/rand.h << 'EOF'
#define RAND_file_name(buf, size) ((const char *)0)
#define RAND_egd(path) (-1)
#define RAND_load_file(path, max) 0
#define RAND_write_file(path) 0
#define RAND_add(buf, num, entropy) ((void)(buf), (void)(num))
EOF
    : > openssl/err.h
    cat > nirssl.c << 'EOF'
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <bearssl.h>
#include <openssl/ssl.h>

struct ssl_ctx_st {
    br_x509_trust_anchor *tas;
    size_t count;
};

struct ssl_method_st {
    int unused;
};

struct nir_conn {
    br_ssl_client_context client;
    br_x509_minimal_context x509;
    unsigned char io[BR_SSL_BUFSIZE_BIDI];
};

struct buffer {
    unsigned char *data;
    size_t len;
};

static void append(void *arg, const void *data, size_t len)
{
    struct buffer *b = arg;
    unsigned char *next = realloc(b->data, b->len + len + 1);

    if (!next)
        return;
    memcpy(next + b->len, data, len);
    b->data = next;
    b->len += len;
}

static unsigned char *copy(const unsigned char *data, size_t len)
{
    unsigned char *out = malloc(len + 1);

    if (out)
        memcpy(out, data, len);
    return out;
}

static void add_anchor(SSL_CTX *ctx, const unsigned char *der, size_t len)
{
    br_x509_decoder_context dc;
    br_x509_trust_anchor ta, *next;
    struct buffer dn = { NULL, 0 };
    br_x509_pkey *key;

    br_x509_decoder_init(&dc, append, &dn);
    br_x509_decoder_push(&dc, der, len);
    key = br_x509_decoder_get_pkey(&dc);
    if (!key) {
        free(dn.data);
        return;
    }
    memset(&ta, 0, sizeof(ta));
    ta.dn.data = dn.data;
    ta.dn.len = dn.len;
    if (br_x509_decoder_isCA(&dc))
        ta.flags = BR_X509_TA_CA;
    ta.pkey.key_type = key->key_type;
    if (key->key_type == BR_KEYTYPE_RSA) {
        ta.pkey.key.rsa.n = copy(key->key.rsa.n, key->key.rsa.nlen);
        ta.pkey.key.rsa.nlen = key->key.rsa.nlen;
        ta.pkey.key.rsa.e = copy(key->key.rsa.e, key->key.rsa.elen);
        ta.pkey.key.rsa.elen = key->key.rsa.elen;
    } else {
        ta.pkey.key.ec.curve = key->key.ec.curve;
        ta.pkey.key.ec.q = copy(key->key.ec.q, key->key.ec.qlen);
        ta.pkey.key.ec.qlen = key->key.ec.qlen;
    }
    next = realloc(ctx->tas, (ctx->count + 1) * sizeof(ta));
    if (!next)
        return;
    ctx->tas = next;
    ctx->tas[ctx->count++] = ta;
}

int SSL_CTX_set_default_verify_paths(SSL_CTX *ctx)
{
    const char *path = getenv("SSL_CERT_FILE");
    br_pem_decoder_context pc;
    struct buffer der = { NULL, 0 };
    unsigned char chunk[1024];
    size_t got, off;
    int wanted = 0;
    FILE *f = fopen(path ? path : "/etc/ssl/cert.pem", "r");

    if (!f) {
        perror("links: cannot open CA bundle");
        return 0;
    }
    br_pem_decoder_init(&pc);
    while ((got = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        for (off = 0; off < got;) {
            off += br_pem_decoder_push(&pc, chunk + off, got - off);
            switch (br_pem_decoder_event(&pc)) {
            case BR_PEM_BEGIN_OBJ:
                wanted = !strcmp(br_pem_decoder_name(&pc), "CERTIFICATE");
                der.len = 0;
                br_pem_decoder_setdest(&pc, wanted ? append : NULL, &der);
                break;
            case BR_PEM_END_OBJ:
                if (wanted)
                    add_anchor(ctx, der.data, der.len);
                wanted = 0;
                break;
            case BR_PEM_ERROR:
                br_pem_decoder_init(&pc);
                wanted = 0;
                break;
            }
        }
    }
    free(der.data);
    fclose(f);
    return ctx->count > 0;
}

const SSL_METHOD *SSLv23_client_method(void)
{
    static const SSL_METHOD method = { 0 };

    return &method;
}

SSL_CTX *SSL_CTX_new(const SSL_METHOD *method)
{
    (void)method;
    return calloc(1, sizeof(SSL_CTX));
}

void SSL_CTX_free(SSL_CTX *ctx)
{
    free(ctx);
}

long SSL_CTX_set_options(SSL_CTX *ctx, long options)
{
    (void)ctx;
    return options;
}

int SSLeay_add_ssl_algorithms(void)
{
    return 1;
}

const char *SSLeay_version(int type)
{
    (void)type;
    return "BearSSL 0.6";
}

SSL *SSL_new(SSL_CTX *ctx)
{
    SSL *ssl = calloc(1, sizeof(*ssl));
    struct nir_conn *c = malloc(sizeof(*c));

    if (!ssl || !c) {
        free(ssl);
        free(c);
        return NULL;
    }
    br_ssl_client_init_full(&c->client, &c->x509, ctx->tas, ctx->count);
    br_ssl_engine_set_buffer(&c->client.eng, c->io, sizeof(c->io), 1);
    ssl->impl = c;
    return ssl;
}

void SSL_free(SSL *ssl)
{
    if (!ssl)
        return;
    free(ssl->impl);
    free(ssl);
}

int SSL_set_fd(SSL *ssl, int fd)
{
    ssl->fd = fd;
    return 1;
}

void nir_ssl_set_host(SSL *ssl, const char *host)
{
    struct nir_conn *c = ssl->impl;

    br_ssl_client_reset(&c->client, host, 0);
}

static int pump(SSL *ssl, unsigned target)
{
    struct nir_conn *c = ssl->impl;
    br_ssl_engine_context *eng = &c->client.eng;
    unsigned char *buf;
    size_t len;
    ssize_t n;

    for (;;) {
        unsigned state = br_ssl_engine_current_state(eng);

        if (state & BR_SSL_CLOSED) {
            int err = br_ssl_engine_last_error(eng);

            if (err)
                fprintf(stderr, "links: TLS error %d\n", err);
            ssl->error = err ? SSL_ERROR_SSL : SSL_ERROR_SYSCALL;
            return err ? -1 : 0;
        }
        if (state & BR_SSL_SENDREC) {
            buf = br_ssl_engine_sendrec_buf(eng, &len);
            n = write(ssl->fd, buf, len);
            if (n > 0) {
                br_ssl_engine_sendrec_ack(eng, n);
                continue;
            }
            ssl->error = n < 0 && (errno == EAGAIN || errno == EINTR) ? SSL_ERROR_WANT_WRITE : SSL_ERROR_SYSCALL;
            return -1;
        }
        if (state & target)
            return 1;
        if (state & BR_SSL_RECVREC) {
            buf = br_ssl_engine_recvrec_buf(eng, &len);
            n = read(ssl->fd, buf, len);
            if (n > 0) {
                br_ssl_engine_recvrec_ack(eng, n);
                continue;
            }
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
                ssl->error = SSL_ERROR_WANT_READ;
                return -1;
            }
            ssl->error = SSL_ERROR_SYSCALL;
            return n < 0 ? -1 : 0;
        }
        ssl->error = SSL_ERROR_SSL;
        return -1;
    }
}

int SSL_connect(SSL *ssl)
{
    return pump(ssl, BR_SSL_SENDAPP);
}

int SSL_read(SSL *ssl, void *out, int max)
{
    struct nir_conn *c = ssl->impl;
    unsigned char *buf;
    size_t len;
    int r = pump(ssl, BR_SSL_RECVAPP);

    if (r <= 0)
        return r;
    buf = br_ssl_engine_recvapp_buf(&c->client.eng, &len);
    if (len > (size_t)max)
        len = max;
    memcpy(out, buf, len);
    br_ssl_engine_recvapp_ack(&c->client.eng, len);
    return (int)len;
}

int SSL_write(SSL *ssl, const void *data, int size)
{
    struct nir_conn *c = ssl->impl;
    unsigned char *buf;
    size_t len;
    int r = pump(ssl, BR_SSL_SENDAPP);

    if (r <= 0)
        return r;
    if (!ssl->pending) {
        buf = br_ssl_engine_sendapp_buf(&c->client.eng, &len);
        if (len > (size_t)size)
            len = size;
        memcpy(buf, data, len);
        br_ssl_engine_sendapp_ack(&c->client.eng, len);
        br_ssl_engine_flush(&c->client.eng, 0);
        ssl->pending = (int)len;
    }
    r = pump(ssl, BR_SSL_SENDAPP | BR_SSL_RECVREC);
    if (r <= 0)
        return r;
    r = ssl->pending;
    ssl->pending = 0;
    return r;
}

int SSL_get_error(const SSL *ssl, int ret)
{
    return ret > 0 ? SSL_ERROR_NONE : ssl->error;
}

int SSL_get_cipher_bits(const SSL *ssl, int *alg_bits)
{
    (void)ssl;
    if (alg_bits)
        *alg_bits = 128;
    return 128;
}

const char *SSL_get_cipher_name(const SSL *ssl)
{
    (void)ssl;
    return "BearSSL";
}

const char *SSL_get_cipher_version(const SSL *ssl)
{
    (void)ssl;
    return "TLSv1.2";
}
EOF
    sed 's/SSL_set_fd(c->ssl, \*b->sock);/&\
{ unsigned char *h = get_host_name(c->url); nir_ssl_set_host(c->ssl, (char *)h); mem_free(h); }/' connect.c > connect.tmp
    cat connect.tmp > connect.c
    DEFS="-I. -DHAVE_CONFIG_H -Dtempnam=links_tempnam -O2 -D_DEFAULT_SOURCE -D_XOPEN_SOURCE=700"
    SRCS=
    for f in af_unix auth bfu block bookmark cache charsets compress \
             connect cookies data default dip directfb dither dns dos \
             drivers error file finger fn_impl font_inc framebuf ftp \
             gif grx hpux html html_gr html_r html_tbl http https img \
             imgcache jpeg jsint kbd language links_ic listedit lru \
             mailto main memory menu objreq os_dep pmshell png sched \
             select session smb string svgalib terminal tiff types url \
             view view_gr vms x xbm nirssl; do
        SRCS="$SRCS $f.c:$f.o"
    done
    pcc "$DEFS" $SRCS
    OBJS=
    for f in af_unix auth bfu block bookmark cache charsets compress \
             connect cookies data default dip directfb dither dns dos \
             drivers error file finger fn_impl font_inc framebuf ftp \
             gif grx hpux html html_gr html_r html_tbl http https img \
             imgcache jpeg jsint kbd language links_ic listedit lru \
             mailto main memory menu objreq os_dep pmshell png sched \
             select session smb string svgalib terminal tiff types url \
             view view_gr vms x xbm nirssl; do
        OBJS="$OBJS $f.o"
    done
    cc -o xlinks $OBJS -lpng -lX11 -lxcb -lXau -lXdmcp -lbearssl -lz -lbz2 -lm
}

package() {
    mkdir -p "$pkgdir/bin"
    cd "$srcdir/links-fc907dd7d0af86aaa9952e5e5f650f78bdf9e9c1"
    mkdir -p "$pkgdir/usr/libexec"
    cp xlinks "$pkgdir/usr/libexec/xlinks"
    printf '#!/bin/sh\nexec /usr/libexec/xlinks -g "$@"\n' > "$pkgdir/bin/xlinks"
    chmod 755 "$pkgdir/usr/libexec/xlinks" "$pkgdir/bin/xlinks"
}
