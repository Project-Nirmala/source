#include <hosttime.h>
#include <clipboard.h>
#include <vmmdev.h>
#include <vmware.h>
#include <vfs.h>
#include <kern.h>

#define VMW_MAGIC       0x564D5868u
#define VMW_PORT        0x5658u
#define VMW_GETVERSION  10u
#define VMW_GETTIME     23u

extern void devfs_add_chr(struct vnode *vn);

uint32_t vmware_call(uint32_t cmd, uint32_t *b)
{
    uint32_t a = VMW_MAGIC, c = cmd, d = VMW_PORT, si = 0, di = 0;

    __asm__ volatile("inl %%dx, %%eax"
                     : "+a"(a), "+b"(*b), "+c"(c), "+d"(d), "+S"(si), "+D"(di)
                     :
                     : "memory");
    return a;
}

bool vmware_present(void)
{
    uint32_t b = ~VMW_MAGIC;

    return vmware_call(VMW_GETVERSION, &b) != 0xFFFFFFFFu && b == VMW_MAGIC;
}

static bool vmw_time(uint64_t *sec)
{
    uint32_t a, b = 0;

    if (!vmware_present())
        return false;
    a = vmware_call(VMW_GETTIME, &b);
    if (a == 0xFFFFFFFFu)
        return false;
    *sec = a;
    return true;
}

static long hosttime_read(struct vnode *vn, uint64_t off, void *buf, size_t n)
{
    char text[24];
    size_t pos = sizeof(text), len;
    uint64_t sec;

    (void)vn;
    if (off || (!vmmdev_time(&sec) && !vmw_time(&sec)))
        return 0;
    text[--pos] = '\n';
    do {
        text[--pos] = (char)('0' + sec % 10);
        sec /= 10;
    } while (sec);
    len = sizeof(text) - pos;
    if (len > n)
        len = n;
    memcpy(buf, text + pos, len);
    return (long)len;
}

static const struct vnops hosttime_ops = { .read = hosttime_read };
static struct vnode hosttime_vnode = { .type = VCHR, .ops = &hosttime_ops, .name = "hosttime", .mode = 020444 };

void hosttime_init(void)
{
    devfs_add_chr(&hosttime_vnode);
    clipboard_init();
}
