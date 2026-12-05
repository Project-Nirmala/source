#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <bearssl.h>

#define MAX_REDIRECTS 8
#define HDR_MAX 16384
#define CA_FILE "/etc/ssl/cert.pem"

struct url {
    int tls;
    int port;
    char host[256];
    char path[2048];
};

struct conn {
    int fd;
    int tls;
    br_ssl_client_context sc;
    br_x509_minimal_context xc;
    br_sslio_context ioc;
    unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
};

struct noanchor {
    const br_x509_class *vtable;
    const br_x509_class **inner;
};

struct bytes {
    unsigned char *p;
    size_t len, cap;
};

static br_x509_trust_anchor *anchors;
static size_t nanchors, capanchors;
static int quiet;

static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);

    if (!q) {
        fputs("wget: out of memory\n", stderr);
        exit(1);
    }
    return q;
}

static void bytes_add(struct bytes *b, const void *src, size_t n)
{
    if (b->len + n > b->cap) {
        b->cap = (b->len + n) * 2 + 256;
        b->p = xrealloc(b->p, b->cap);
    }
    memcpy(b->p + b->len, src, n);
    b->len += n;
}

static void dn_sink(void *ctx, const void *buf, size_t len)
{
    bytes_add(ctx, buf, len);
}

static void der_sink(void *ctx, const void *buf, size_t len)
{
    bytes_add(ctx, buf, len);
}

static unsigned char *dup_bytes(const unsigned char *p, size_t n)
{
    unsigned char *q = xrealloc(NULL, n);

    memcpy(q, p, n);
    return q;
}

static void add_anchor(const unsigned char *der, size_t len)
{
    br_x509_decoder_context dc;
    struct bytes dn = { 0, 0, 0 };
    br_x509_pkey *pk;
    br_x509_trust_anchor *ta;

    br_x509_decoder_init(&dc, dn_sink, &dn);
    br_x509_decoder_push(&dc, der, len);
    pk = br_x509_decoder_get_pkey(&dc);
    if (!pk || !br_x509_decoder_isCA(&dc)) {
        free(dn.p);
        return;
    }
    if (nanchors == capanchors) {
        capanchors = capanchors ? capanchors * 2 : 128;
        anchors = xrealloc(anchors, capanchors * sizeof(*anchors));
    }
    ta = &anchors[nanchors];
    memset(ta, 0, sizeof(*ta));
    ta->dn.data = dn.p;
    ta->dn.len = dn.len;
    ta->flags = BR_X509_TA_CA;
    ta->pkey.key_type = pk->key_type;
    if (pk->key_type == BR_KEYTYPE_RSA) {
        ta->pkey.key.rsa.n = dup_bytes(pk->key.rsa.n, pk->key.rsa.nlen);
        ta->pkey.key.rsa.nlen = pk->key.rsa.nlen;
        ta->pkey.key.rsa.e = dup_bytes(pk->key.rsa.e, pk->key.rsa.elen);
        ta->pkey.key.rsa.elen = pk->key.rsa.elen;
    } else if (pk->key_type == BR_KEYTYPE_EC) {
        ta->pkey.key.ec.curve = pk->key.ec.curve;
        ta->pkey.key.ec.q = dup_bytes(pk->key.ec.q, pk->key.ec.qlen);
        ta->pkey.key.ec.qlen = pk->key.ec.qlen;
    } else {
        free(dn.p);
        return;
    }
    nanchors++;
}

static int load_anchors(const char *path)
{
    br_pem_decoder_context pc;
    struct bytes der = { 0, 0, 0 };
    unsigned char buf[4096];
    int fd = open(path, O_RDONLY), inobj = 0;
    long n;

    if (fd < 0)
        return -1;
    br_pem_decoder_init(&pc);
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        size_t off = 0;

        while (off < (size_t)n) {
            int ev;

            off += br_pem_decoder_push(&pc, buf + off, (size_t)n - off);
            ev = br_pem_decoder_event(&pc);
            if (ev == BR_PEM_BEGIN_OBJ) {
                const char *name = br_pem_decoder_name(&pc);

                inobj = !strcmp(name, "CERTIFICATE") || !strcmp(name, "X509 CERTIFICATE");
                der.len = 0;
                if (inobj)
                    br_pem_decoder_setdest(&pc, der_sink, &der);
                else
                    br_pem_decoder_setdest(&pc, NULL, NULL);
            } else if (ev == BR_PEM_END_OBJ && inobj) {
                add_anchor(der.p, der.len);
                inobj = 0;
            }
        }
    }
    close(fd);
    free(der.p);
    return nanchors ? 0 : -1;
}

static void na_start_chain(const br_x509_class **ctx, const char *server_name)
{
    struct noanchor *na = (struct noanchor *)ctx;

    (*na->inner)->start_chain(na->inner, server_name);
}

static void na_start_cert(const br_x509_class **ctx, uint32_t length)
{
    struct noanchor *na = (struct noanchor *)ctx;

    (*na->inner)->start_cert(na->inner, length);
}

static void na_append(const br_x509_class **ctx, const unsigned char *buf, size_t len)
{
    struct noanchor *na = (struct noanchor *)ctx;

    (*na->inner)->append(na->inner, buf, len);
}

static void na_end_cert(const br_x509_class **ctx)
{
    struct noanchor *na = (struct noanchor *)ctx;

    (*na->inner)->end_cert(na->inner);
}

static unsigned na_end_chain(const br_x509_class **ctx)
{
    struct noanchor *na = (struct noanchor *)ctx;
    unsigned r = (*na->inner)->end_chain(na->inner);

    return r == BR_ERR_X509_NOT_TRUSTED ? 0 : r;
}

static const br_x509_pkey *na_get_pkey(const br_x509_class *const *ctx, unsigned *usages)
{
    struct noanchor *na = (struct noanchor *)ctx;

    return (*na->inner)->get_pkey(na->inner, usages);
}

static const br_x509_class noanchor_vtable = {
    sizeof(struct noanchor),
    na_start_chain,
    na_start_cert,
    na_append,
    na_end_cert,
    na_end_chain,
    na_get_pkey
};

static struct noanchor noanchor;

static int sock_read(void *ctx, unsigned char *buf, size_t len)
{
    long n = read(*(int *)ctx, buf, len);

    return n <= 0 ? -1 : (int)n;
}

static int sock_write(void *ctx, const unsigned char *buf, size_t len)
{
    long n = write(*(int *)ctx, buf, len);

    return n <= 0 ? -1 : (int)n;
}

static int parse_url(const char *s, struct url *u)
{
    const char *p = s, *slash;
    char *colon;
    size_t n;

    memset(u, 0, sizeof(*u));
    if (!strncmp(p, "https://", 8)) {
        u->tls = 1;
        u->port = 443;
        p += 8;
    } else if (!strncmp(p, "http://", 7)) {
        u->port = 80;
        p += 7;
    } else {
        return -1;
    }
    slash = p + strcspn(p, "/?#");
    n = (size_t)(slash - p);
    if (!n || n >= sizeof(u->host))
        return -1;
    memcpy(u->host, p, n);
    colon = strchr(u->host, ':');
    if (colon) {
        *colon = 0;
        u->port = atoi(colon + 1);
    }
    if (*slash == '/')
        snprintf(u->path, sizeof(u->path), "%s", slash);
    else if (*slash == '?')
        snprintf(u->path, sizeof(u->path), "/%s", slash);
    else
        strcpy(u->path, "/");
    return 0;
}

static int conn_read(struct conn *c, void *buf, size_t n)
{
    if (c->tls)
        return br_sslio_read(&c->ioc, buf, n);
    return (int)read(c->fd, buf, n);
}

static int conn_write_all(struct conn *c, const void *buf, size_t n)
{
    if (c->tls) {
        if (br_sslio_write_all(&c->ioc, buf, n) < 0)
            return -1;
        return br_sslio_flush(&c->ioc);
    }
    while (n) {
        long w = write(c->fd, buf, n);

        if (w <= 0)
            return -1;
        buf = (const char *)buf + w;
        n -= (size_t)w;
    }
    return 0;
}

static void conn_close(struct conn *c)
{
    if (c->tls)
        br_sslio_close(&c->ioc);
    close(c->fd);
}

static int conn_open(struct conn *c, const struct url *u, int insecure)
{
    struct sockaddr_in sa;
    unsigned ip;
    int try;

    memset(c, 0, sizeof(*c));
    if (resolve(u->host, &ip) < 0) {
        fprintf(stderr, "wget: cannot resolve %s\n", u->host);
        return -1;
    }
    for (try = 0; try < 4; try++) {
        c->fd = socket(AF_INET, SOCK_STREAM, 0);
        memset(&sa, 0, sizeof(sa));
        sa.sin_family = AF_INET;
        sa.sin_port = htons(u->port);
        sa.sin_addr.s_addr = ip;
        if (c->fd >= 0 && connect(c->fd, &sa, sizeof(sa)) == 0)
            break;
        if (c->fd >= 0)
            close(c->fd);
        c->fd = -1;
        if (try < 3)
            sleep(1);
    }
    if (c->fd < 0) {
        fprintf(stderr, "wget: cannot connect to %s\n", u->host);
        return -1;
    }
    if (!u->tls)
        return 0;
    if (!nanchors && load_anchors(getenv("SSL_CERT_FILE") ? getenv("SSL_CERT_FILE") : CA_FILE) < 0 && !insecure) {
        fprintf(stderr, "wget: cannot load CA certificates from %s\n", getenv("SSL_CERT_FILE") ? getenv("SSL_CERT_FILE") : CA_FILE);
        close(c->fd);
        return -1;
    }
    br_ssl_client_init_full(&c->sc, &c->xc, anchors, nanchors);
    br_ssl_engine_set_buffer(&c->sc.eng, c->iobuf, sizeof(c->iobuf), 1);
    if (insecure) {
        noanchor.vtable = &noanchor_vtable;
        noanchor.inner = &c->xc.vtable;
        br_ssl_engine_set_x509(&c->sc.eng, &noanchor.vtable);
    }
    br_ssl_client_reset(&c->sc, u->host, 0);
    br_sslio_init(&c->ioc, &c->sc.eng, sock_read, &c->fd, sock_write, &c->fd);
    c->tls = 1;
    return 0;
}

static int read_headers(struct conn *c, struct bytes *hdr, size_t *body_off)
{
    unsigned char buf[2048];
    int n;

    for (;;) {
        size_t i, from = hdr->len > 3 ? hdr->len - 3 : 0;

        n = conn_read(c, buf, sizeof(buf));
        if (n <= 0)
            return -1;
        bytes_add(hdr, buf, (size_t)n);
        for (i = from; i + 3 < hdr->len; i++)
            if (!memcmp(hdr->p + i, "\r\n\r\n", 4)) {
                *body_off = i + 4;
                return 0;
            }
        if (hdr->len > HDR_MAX)
            return -1;
    }
}

static char *header_value(const char *hdr, size_t len, const char *name)
{
    size_t nl = strlen(name), i = 0;

    while (i < len) {
        const char *line = hdr + i;
        size_t ll = 0;

        while (i + ll < len && line[ll] != '\r' && line[ll] != '\n')
            ll++;
        if (ll > nl + 1 && !strncasecmp(line, name, nl) && line[nl] == ':') {
            const char *v = line + nl + 1;
            char *out;

            while (*v == ' ' || *v == '\t')
                v++;
            out = xrealloc(NULL, (size_t)(line + ll - v) + 1);
            memcpy(out, v, (size_t)(line + ll - v));
            out[line + ll - v] = 0;
            return out;
        }
        i += ll;
        while (i < len && (hdr[i] == '\r' || hdr[i] == '\n'))
            i++;
    }
    return NULL;
}

static void absolute_url(const struct url *base, const char *loc, char *out, size_t size)
{
    if (!strncmp(loc, "http://", 7) || !strncmp(loc, "https://", 8)) {
        snprintf(out, size, "%s", loc);
        return;
    }
    if (loc[0] == '/') {
        snprintf(out, size, "%s://%s:%d%s", base->tls ? "https" : "http", base->host, base->port, loc);
        return;
    }
    {
        char dir[2048];
        char *s;

        snprintf(dir, sizeof(dir), "%s", base->path);
        s = strrchr(dir, '/');
        if (s)
            s[1] = 0;
        snprintf(out, size, "%s://%s:%d%s%s", base->tls ? "https" : "http", base->host, base->port, dir, loc);
    }
}

struct rd {
    struct conn *c;
    unsigned char buf[4096];
    size_t pos, len;
};

static int rd_fill(struct rd *r)
{
    int n;

    if (r->pos < r->len)
        return 1;
    n = conn_read(r->c, r->buf, sizeof(r->buf));
    if (n <= 0)
        return 0;
    r->pos = 0;
    r->len = (size_t)n;
    return 1;
}

static int write_full(int fd, const void *buf, size_t n)
{
    const char *p = buf;

    while (n) {
        long w = write(fd, p, n);

        if (w <= 0)
            return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

static int rd_line(struct rd *r, char *line, size_t size)
{
    size_t n = 0;

    for (;;) {
        char ch;

        if (!rd_fill(r))
            return -1;
        ch = (char)r->buf[r->pos++];
        if (ch == '\n')
            break;
        if (ch != '\r' && n + 1 < size)
            line[n++] = ch;
    }
    line[n] = 0;
    return 0;
}

static int copy_stream(struct rd *r, int outfd, long limit)
{
    while (limit != 0) {
        size_t n;

        if (!rd_fill(r))
            return limit < 0 ? 0 : -1;
        n = r->len - r->pos;
        if (limit > 0 && (long)n > limit)
            n = (size_t)limit;
        if (write_full(outfd, r->buf + r->pos, n) < 0)
            return -1;
        r->pos += n;
        if (limit > 0)
            limit -= (long)n;
    }
    return 0;
}

static int copy_chunked(struct rd *r, int outfd)
{
    char line[128];

    for (;;) {
        long size;

        if (rd_line(r, line, sizeof(line)) < 0)
            return -1;
        size = strtol(line, NULL, 16);
        if (size < 0)
            return -1;
        if (size == 0)
            break;
        if (copy_stream(r, outfd, size) < 0 || rd_line(r, line, sizeof(line)) < 0)
            return -1;
    }
    while (rd_line(r, line, sizeof(line)) == 0 && line[0])
        ;
    return 0;
}

static int fetch(const char *start, int outfd, int insecure)
{
    char cur[4096];
    int hops;

    snprintf(cur, sizeof(cur), "%s", start);
    for (hops = 0; hops <= MAX_REDIRECTS; hops++) {
        struct url u;
        struct conn *c;
        struct bytes hdr = { 0, 0, 0 };
        size_t body_off = 0;
        char req[3072], *loc;
        int status, n;

        if (parse_url(cur, &u) < 0) {
            fprintf(stderr, "wget: unsupported URL: %s\n", cur);
            return 1;
        }
        c = xrealloc(NULL, sizeof(*c));
        if (conn_open(c, &u, insecure) < 0)
            return 1;
        n = snprintf(req, sizeof(req),
                     "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: nirmala-wget\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
                     u.path, u.host);
        if (conn_write_all(c, req, (size_t)n) < 0 || read_headers(c, &hdr, &body_off) < 0) {
            if (c->tls)
                fprintf(stderr, "wget: TLS error %d talking to %s\n", br_ssl_engine_last_error(&c->sc.eng), u.host);
            else
                fprintf(stderr, "wget: connection failed: %s\n", u.host);
            return 1;
        }
        status = hdr.len > 12 ? atoi((char *)hdr.p + 9) : 0;
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            loc = header_value((char *)hdr.p, body_off, "Location");
            conn_close(c);
            free(c);
            free(hdr.p);
            if (!loc) {
                fputs("wget: redirect without Location\n", stderr);
                return 1;
            }
            absolute_url(&u, loc, cur, sizeof(cur));
            free(loc);
            continue;
        }
        if (status < 200 || status >= 300) {
            fprintf(stderr, "wget: server returned HTTP %d for %s\n", status, cur);
            return 1;
        }
        {
            struct rd *r = xrealloc(NULL, sizeof(*r));
            char *te = header_value((char *)hdr.p, body_off, "Transfer-Encoding");
            char *cl = header_value((char *)hdr.p, body_off, "Content-Length");
            int rc;

            r->c = c;
            r->pos = 0;
            r->len = hdr.len - body_off;
            if (r->len > sizeof(r->buf))
                return 1;
            memcpy(r->buf, hdr.p + body_off, r->len);
            if (te && !strncasecmp(te, "chunked", 7))
                rc = copy_chunked(r, outfd);
            else
                rc = copy_stream(r, outfd, cl ? atol(cl) : -1);
            free(te);
            free(cl);
            free(r);
            free(hdr.p);
            if (rc < 0) {
                fputs("wget: download interrupted\n", stderr);
                return 1;
            }
        }
        if (c->tls && br_ssl_engine_current_state(&c->sc.eng) == BR_SSL_CLOSED) {
            int err = br_ssl_engine_last_error(&c->sc.eng);

            if (err != 0 && err != BR_ERR_IO) {
                fprintf(stderr, "wget: TLS error %d\n", err);
                return 1;
            }
        }
        conn_close(c);
        free(c);
        return 0;
    }
    fputs("wget: too many redirects\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    const char *outpath = NULL, *url = NULL;
    int i, insecure = 0, outfd = 1, rc;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-O") && i + 1 < argc)
            outpath = argv[++i];
        else if (!strcmp(argv[i], "-q"))
            quiet = 1;
        else if (!strcmp(argv[i], "--no-check-certificate") || !strcmp(argv[i], "-k"))
            insecure = 1;
        else if (!url)
            url = argv[i];
        else
            url = NULL;
    }
    if (!url) {
        fputs("usage: wget [-q] [-k] [-O file] http[s]://host[:port]/path\n", stderr);
        return 1;
    }
    if (outpath && strcmp(outpath, "-")) {
        outfd = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (outfd < 0) {
            fprintf(stderr, "wget: cannot write %s\n", outpath);
            return 1;
        }
    }
    rc = fetch(url, outfd, insecure);
    if (outfd != 1)
        close(outfd);
    if (rc && outfd != 1)
        unlink(outpath);
    return rc;
}
