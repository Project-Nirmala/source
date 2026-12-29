#include <clipboard.h>
#include <vmmdev.h>
#include <vmware.h>
#include <vfs.h>
#include <mm.h>
#include <kern.h>
#include <sys/errno.h>

#define CLIP_MAX            32768u
#define WIDE_MAX            (CLIP_MAX * 2 + 1)

#define REQ_VERSION         0x00010001u
#define REQ_HGCM_CONNECT    60u
#define REQ_HGCM_CALL64     63u
#define HGCM_DONE           1u
#define HGCM_LOC_EXISTING   2u
#define PARM_32BIT          1u
#define PARM_IN             5u
#define PARM_OUT            6u
#define SPIN_LIMIT          50000000u

#define SHCL_GET_WAIT       1u
#define SHCL_REPORT_FORMATS 2u
#define SHCL_DATA_READ      3u
#define SHCL_DATA_WRITE     4u
#define SHCL_MSG_QUIT       1u
#define SHCL_MSG_READ_DATA  2u
#define SHCL_MSG_FORMATS    3u
#define SHCL_FMT_UNICODE    1u

#define VMW_GETSELLENGTH    6u
#define VMW_GETNEXTPIECE    7u
#define VMW_SETSELLENGTH    8u
#define VMW_SETNEXTPIECE    9u

struct hgcm {
    uint32_t size;
    uint32_t version;
    uint32_t type;
    int32_t  rc;
    uint32_t reserved1;
    uint32_t reserved2;
    uint32_t flags;
    int32_t  result;
};

struct parm {
    uint32_t type;
    union {
        uint32_t value;
        struct {
            uint32_t size;
            uint64_t addr;
        } __attribute__((packed)) buf;
    } u;
} __attribute__((packed));

struct connect_req {
    struct hgcm hdr;
    uint32_t    loc;
    char        name[128];
    uint32_t    client;
};

struct call_req {
    struct hgcm hdr;
    uint32_t    client;
    uint32_t    function;
    uint32_t    count;
    struct parm p[3];
};

_Static_assert(sizeof(struct parm) == 16, "HGCM parameter layout");
_Static_assert(__builtin_offsetof(struct call_req, p) == 44, "HGCM call layout");

extern void devfs_add_chr(struct vnode *vn);

static char text[CLIP_MAX];
static char incoming[CLIP_MAX];
static uint16_t wide[WIDE_MAX];
static size_t text_len;
static uint32_t seq = 1;
static paddr_t call_page, wait_page;
static uint32_t client;
static bool waiting, host_pending;

static void *prepare(paddr_t page, uint32_t size, uint32_t type)
{
    struct hgcm *h = P2V(page);

    memset(h, 0, size);
    h->size = size;
    h->version = REQ_VERSION;
    h->type = type;
    h->rc = -1;
    return h;
}

static bool submit(paddr_t page)
{
    volatile struct hgcm *h = P2V(page);

    return vmmdev_submit(page) && h->rc >= 0;
}

static bool finish(paddr_t page)
{
    volatile struct hgcm *h = P2V(page);
    uint32_t spins;

    for (spins = 0; !(h->flags & HGCM_DONE); spins++) {
        if (spins > SPIN_LIMIT)
            return false;
        cpu_pause();
    }
    return h->result >= 0;
}

static struct call_req *call_prepare(paddr_t page, uint32_t function, uint32_t count)
{
    struct call_req *r = prepare(page, 44 + count * sizeof(struct parm), REQ_HGCM_CALL64);

    r->client = client;
    r->function = function;
    r->count = count;
    return r;
}

static void parm_value(struct parm *p, uint32_t value)
{
    p->type = PARM_32BIT;
    p->u.value = value;
}

static void parm_buffer(struct parm *p, uint32_t type, const void *buf, uint32_t size)
{
    p->type = type;
    p->u.buf.size = size;
    p->u.buf.addr = (uint64_t)(uintptr_t)buf;
}

static paddr_t low_page(void)
{
    paddr_t page = pmm_alloc_zero();

    if (page >> 32) {
        pmm_free(page);
        return 0;
    }
    return page;
}

static void arm_wait(void)
{
    struct call_req *r = call_prepare(wait_page, SHCL_GET_WAIT, 2);

    parm_value(&r->p[0], 0);
    parm_value(&r->p[1], 0);
    waiting = submit(wait_page);
}

static bool vbox_connect(void)
{
    static const char service[] = "VBoxSharedClipboard";
    struct connect_req *r;

    if (client)
        return true;
    if (!call_page)
        call_page = low_page();
    if (!wait_page)
        wait_page = low_page();
    if (!call_page || !wait_page)
        return false;
    r = prepare(call_page, sizeof(*r), REQ_HGCM_CONNECT);
    r->loc = HGCM_LOC_EXISTING;
    memcpy(r->name, service, sizeof(service));
    if (!submit(call_page) || !finish(call_page))
        return false;
    client = r->client;
    arm_wait();
    return true;
}

static uint32_t to_wide(void)
{
    size_t i = 0, o = 0;

    while (i < text_len) {
        uint32_t c = (uint8_t)text[i++];
        unsigned more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;

        if (more)
            c &= 0x3Fu >> more;
        while (more-- && i < text_len && ((uint8_t)text[i] & 0xC0) == 0x80)
            c = c << 6 | ((uint8_t)text[i++] & 0x3F);
        if (c == '\n')
            wide[o++] = '\r';
        if (c >= 0x10000) {
            c -= 0x10000;
            wide[o++] = (uint16_t)(0xD800 | c >> 10);
            wide[o++] = (uint16_t)(0xDC00 | (c & 0x3FF));
        } else {
            wide[o++] = (uint16_t)c;
        }
    }
    wide[o++] = 0;
    return (uint32_t)(o * 2);
}

static void commit(size_t len)
{
    if (len == text_len && !memcmp(text, incoming, len))
        return;
    memcpy(text, incoming, len);
    text_len = len;
    seq = (seq + 1) & 0x7FFFFFFF;
    if (!seq)
        seq = 1;
}

static void from_wide(size_t units)
{
    size_t i = 0, len = 0;

    while (i < units && wide[i] && len + 4 <= CLIP_MAX) {
        uint32_t c = wide[i++];

        if (c == '\r')
            continue;
        if (c >= 0xD800 && c < 0xDC00 && i < units)
            c = 0x10000 + ((c - 0xD800) << 10) + (wide[i++] - 0xDC00);
        if (c < 0x80) {
            incoming[len++] = (char)c;
        } else if (c < 0x800) {
            incoming[len++] = (char)(0xC0 | c >> 6);
            incoming[len++] = (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            incoming[len++] = (char)(0xE0 | c >> 12);
            incoming[len++] = (char)(0x80 | (c >> 6 & 0x3F));
            incoming[len++] = (char)(0x80 | (c & 0x3F));
        } else {
            incoming[len++] = (char)(0xF0 | c >> 18);
            incoming[len++] = (char)(0x80 | (c >> 12 & 0x3F));
            incoming[len++] = (char)(0x80 | (c >> 6 & 0x3F));
            incoming[len++] = (char)(0x80 | (c & 0x3F));
        }
    }
    commit(len);
}

static void vbox_send(void)
{
    uint32_t bytes = to_wide();
    struct call_req *r = call_prepare(call_page, SHCL_DATA_WRITE, 2);

    parm_value(&r->p[0], SHCL_FMT_UNICODE);
    parm_buffer(&r->p[1], PARM_IN, wide, bytes);
    if (submit(call_page))
        finish(call_page);
}

static void vbox_fetch(void)
{
    struct call_req *r = call_prepare(call_page, SHCL_DATA_READ, 3);

    parm_value(&r->p[0], SHCL_FMT_UNICODE);
    parm_buffer(&r->p[1], PARM_OUT, wide, sizeof(wide));
    parm_value(&r->p[2], 0);
    if (!submit(call_page) || !finish(call_page))
        return;
    if (r->p[2].u.value && r->p[2].u.value <= sizeof(wide))
        from_wide(r->p[2].u.value / 2);
}

static void vbox_poll(void)
{
    volatile struct hgcm *h;
    struct call_req *r;
    int budget = 4;

    if (!vbox_connect())
        return;
    if (!waiting)
        arm_wait();
    h = P2V(wait_page);
    r = P2V(wait_page);
    while (waiting && budget-- && (h->flags & HGCM_DONE)) {
        uint32_t message = h->result >= 0 ? r->p[0].u.value : 0;
        uint32_t formats = r->p[1].u.value;

        if (message == SHCL_MSG_QUIT) {
            client = 0;
            waiting = false;
            return;
        }
        if (message == SHCL_MSG_FORMATS)
            host_pending = (formats & SHCL_FMT_UNICODE) != 0;
        if (message == SHCL_MSG_READ_DATA && (formats & SHCL_FMT_UNICODE))
            vbox_send();
        arm_wait();
    }
    if (host_pending) {
        host_pending = false;
        vbox_fetch();
    }
}

static void vbox_publish(void)
{
    struct call_req *r;

    if (!vbox_connect())
        return;
    host_pending = false;
    r = call_prepare(call_page, SHCL_REPORT_FORMATS, 1);
    parm_value(&r->p[0], SHCL_FMT_UNICODE);
    if (submit(call_page))
        finish(call_page);
}

static void vmw_fetch(void)
{
    uint32_t len, piece = 0, b = 0;
    size_t i, n = 0;

    len = vmware_call(VMW_GETSELLENGTH, &b);
    if (!len || len > CLIP_MAX)
        return;
    for (i = 0; i < len; i++) {
        if (!(i % 4)) {
            b = 0;
            piece = vmware_call(VMW_GETNEXTPIECE, &b);
        }
        if ((char)(piece >> (i % 4 * 8)) != '\r')
            incoming[n++] = (char)(piece >> (i % 4 * 8));
    }
    commit(n);
}

static void vmw_publish(void)
{
    uint32_t b = (uint32_t)text_len;
    size_t i, j;

    vmware_call(VMW_SETSELLENGTH, &b);
    for (i = 0; i < text_len; i += 4) {
        b = 0;
        for (j = 0; j < 4 && i + j < text_len; j++)
            b |= (uint32_t)(uint8_t)text[i + j] << (j * 8);
        vmware_call(VMW_SETNEXTPIECE, &b);
    }
}

static bool is_vbox(void)
{
    return vmmdev_present();
}

static bool clip_update(void)
{
    if (is_vbox())
        vbox_poll();
    else if (vmware_present())
        vmw_fetch();
    else
        return false;
    return true;
}

static long clip_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    (void)vn;
    if (!off)
        clip_update();
    if (off >= text_len)
        return 0;
    if (n > text_len - off)
        n = (size_t)(text_len - off);
    memcpy(buf, text + off, n);
    return (long)n;
}

static long clip_write(struct vnode *vn, uint64_t off, const void *buf, size_t n)
{
    (void)vn;
    if (off >= CLIP_MAX)
        return -ENOSPC;
    if (off > text_len)
        off = text_len;
    if (n > CLIP_MAX - off)
        n = (size_t)(CLIP_MAX - off);
    memcpy(text + off, buf, n);
    text_len = (size_t)off + n;
    if (is_vbox())
        vbox_publish();
    else if (vmware_present())
        vmw_publish();
    return (long)n;
}

static long clip_ioctl(struct vnode *vn, uint64_t req, uint64_t arg)
{
    (void)vn;
    (void)arg;
    if (req != CLIPIOC_POLL)
        return -ENOTTY;
    return clip_update() ? (long)seq : -ENODEV;
}

static const struct vnops clip_ops = { .read = clip_read, .write = clip_write, .ioctl = clip_ioctl };
static struct vnode clip_vnode = { .type = VCHR, .ops = &clip_ops, .name = "clipboard", .mode = 020660, .gid = 44 };

void clipboard_init(void)
{
    devfs_add_chr(&clip_vnode);
}
