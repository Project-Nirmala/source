#define _KERNEL_SYSCTL
#include <sys/sysctl.h>
#include <sys/errno.h>
#include <sys/version.h>
#include <uaccess.h>
#include <proc.h>
#include <smp.h>
#include <mm.h>
#include <swap.h>
#include <cpu.h>
#include <smbios.h>
#include <kern.h>

struct knode {
    int parent;
    int num;
    uint32_t flags;
    const char *name;
};

enum {
    KERN_UPTIME_ID = 1000, KERN_PROCS_ID, VM_FREEMEM_ID,
    VM_SWAPTOTAL_ID, VM_SWAPFREE_ID,
    HW_VENDOR_ID, HW_PRODUCT_ID, HW_VERSION_ID
};

#define RO(t) (CTLFLAG_PERMANENT | CTLFLAG_READONLY | (t))

static const struct knode nodes[] = {
    { 0, CTL_KERN, RO(CTLTYPE_NODE), "kern" },
    { 0, CTL_VM, RO(CTLTYPE_NODE), "vm" },
    { 0, CTL_HW, RO(CTLTYPE_NODE), "hw" },
    { CTL_KERN, KERN_OSTYPE, RO(CTLTYPE_STRING), "ostype" },
    { CTL_KERN, KERN_OSRELEASE, RO(CTLTYPE_STRING), "osrelease" },
    { CTL_KERN, KERN_VERSION, RO(CTLTYPE_STRING), "version" },
    { CTL_KERN, KERN_HOSTNAME, CTLFLAG_PERMANENT | CTLFLAG_READWRITE | CTLTYPE_STRING, "hostname" },
    { CTL_KERN, KERN_UPTIME_ID, RO(CTLTYPE_QUAD), "uptime" },
    { CTL_KERN, KERN_PROCS_ID, RO(CTLTYPE_INT), "procs" },
    { CTL_HW, HW_MACHINE, RO(CTLTYPE_STRING), "machine" },
    { CTL_HW, HW_NCPU, RO(CTLTYPE_INT), "ncpu" },
    { CTL_HW, HW_PAGESIZE, RO(CTLTYPE_INT), "pagesize" },
    { CTL_HW, HW_PHYSMEM, RO(CTLTYPE_QUAD), "physmem" },
    { CTL_HW, HW_VENDOR_ID, RO(CTLTYPE_STRING), "vendor" },
    { CTL_HW, HW_PRODUCT_ID, RO(CTLTYPE_STRING), "product" },
    { CTL_HW, HW_VERSION_ID, RO(CTLTYPE_STRING), "version" },
    { CTL_VM, VM_FREEMEM_ID, RO(CTLTYPE_QUAD), "freemem" },
    { CTL_VM, VM_SWAPTOTAL_ID, RO(CTLTYPE_QUAD), "swaptotal" },
    { CTL_VM, VM_SWAPFREE_ID, RO(CTLTYPE_QUAD), "swapfree" },
};

#define NNODES (sizeof(nodes) / sizeof(nodes[0]))

static int child_count(int num)
{
    size_t i;
    int n = 0;

    for (i = 0; i < NNODES; i++)
        if (nodes[i].parent == num)
            n++;
    return n;
}

static size_t node_size(const struct knode *k)
{
    switch (SYSCTL_TYPE(k->flags)) {
    case CTLTYPE_INT:
        return sizeof(int);
    case CTLTYPE_QUAD:
        return sizeof(uint64_t);
    case CTLTYPE_NODE:
        return sizeof(struct sysctlnode);
    default:
        return k->flags & CTLFLAG_READWRITE & ~CTLFLAG_READONLY ? 65 : 0;
    }
}

static long query(int parent, uint64_t oldp, uint64_t oldlenp)
{
    struct sysctlnode out;
    size_t avail = 0, off = 0, i, j;

    if (oldp && oldlenp && copy_from_user(&avail, oldlenp, sizeof(avail)) < 0)
        return -EFAULT;
    for (i = 0; i < NNODES; i++) {
        if (nodes[i].parent != parent)
            continue;
        if (oldp && off + sizeof(out) <= avail) {
            memset(&out, 0, sizeof(out));
            out.sysctl_flags = SYSCTL_VERSION | nodes[i].flags;
            out.sysctl_num = nodes[i].num;
            for (j = 0; nodes[i].name[j] && j < SYSCTL_NAMELEN - 1; j++)
                out.sysctl_name[j] = nodes[i].name[j];
            out.sysctl_ver = 1;
            if (SYSCTL_TYPE(nodes[i].flags) == CTLTYPE_NODE) {
                out.sysctl_csize = child_count(nodes[i].num);
                out.sysctl_clen = out.sysctl_csize;
            }
            out.sysctl_size = node_size(&nodes[i]);
            if (copy_to_user(oldp + off, &out, sizeof(out)) < 0)
                return -EFAULT;
        }
        off += sizeof(out);
    }
    if (oldlenp && copy_to_user(oldlenp, &off, sizeof(off)) < 0)
        return -EFAULT;
    return oldp && off > avail ? -ENOMEM : 0;
}

long sys_sysctl(uint64_t uname, uint64_t namelen, uint64_t oldp, uint64_t oldlenp,
                uint64_t newp, uint64_t newlen, char *host)
{
    int name[CTL_MAXNAME], parent = 0, num = 0;
    const struct knode *k = NULL;
    const char *str = NULL;
    uint64_t val = 0;
    uint32_t small;
    const void *data = &val;
    size_t len = 0, avail = 0, i, d;
    char tmp[65];

    if (namelen == 0 || namelen > CTL_MAXNAME)
        return -EINVAL;
    if (copy_from_user(name, uname, namelen * sizeof(int)) < 0)
        return -EFAULT;
    for (d = 0; d < namelen; d++) {
        if (name[d] == CTL_QUERY && d == namelen - 1)
            return query(parent, oldp, oldlenp);
        if (name[d] == CTL_DESCRIBE || name[d] == CTL_CREATE || name[d] == CTL_DESTROY)
            return -EOPNOTSUPP;
        for (i = 0, k = NULL; i < NNODES; i++)
            if (nodes[i].parent == parent && nodes[i].num == name[d])
                k = &nodes[i];
        if (!k)
            return -ENOENT;
        if (SYSCTL_TYPE(k->flags) != CTLTYPE_NODE && d != namelen - 1)
            return -ENOTDIR;
        num = k->num;
        parent = k->num;
    }
    if (SYSCTL_TYPE(k->flags) == CTLTYPE_NODE)
        return -EISDIR;

    if (k->parent == CTL_KERN) {
        if (num == KERN_OSTYPE)
            str = "Nirmala";
        else if (num == KERN_OSRELEASE)
            str = NIRMALA_VERSION;
        else if (num == KERN_VERSION)
            str = "NirmalaSYS " NIRMALA_CODENAME;
        else if (num == KERN_HOSTNAME)
            str = host;
        else if (num == KERN_UPTIME_ID)
            val = pit_ticks() / pit_hz();
        else
            val = proc_count();
    } else if (k->parent == CTL_HW) {
        if (num == HW_MACHINE)
            str = "x86_64";
        else if (num == HW_NCPU)
            val = smp_cpu_count();
        else if (num == HW_PAGESIZE)
            val = PAGE_SIZE;
        else if (num == HW_VENDOR_ID)
            str = smbios_vendor;
        else if (num == HW_PRODUCT_ID)
            str = smbios_product;
        else if (num == HW_VERSION_ID)
            str = smbios_version;
        else
            val = pmm_total_pages() * PAGE_SIZE;
    } else {
        if (num == VM_FREEMEM_ID)
            val = pmm_free_pages() * PAGE_SIZE;
        else if (num == VM_SWAPTOTAL_ID)
            val = swap_total_bytes();
        else
            val = swap_free_bytes();
    }

    if (str) {
        data = str;
        len = strlen(str) + 1;
    } else if (SYSCTL_TYPE(k->flags) == CTLTYPE_INT) {
        small = (uint32_t)val;
        data = &small;
        len = sizeof(small);
    } else {
        len = sizeof(val);
    }

    if (newp) {
        if (!(k->flags & CTLFLAG_READWRITE & ~CTLFLAG_READONLY))
            return -EPERM;
        if (curproc->euid != 0)
            return -EPERM;
        if (newlen == 0 || newlen > 64)
            return -EINVAL;
        if (copy_from_user(tmp, newp, newlen) < 0)
            return -EFAULT;
        tmp[newlen] = 0;
    }
    if (oldlenp) {
        if (copy_from_user(&avail, oldlenp, sizeof(avail)) < 0)
            return -EFAULT;
        if (oldp && copy_to_user(oldp, data, len < avail ? len : avail) < 0)
            return -EFAULT;
        if (copy_to_user(oldlenp, &len, sizeof(len)) < 0)
            return -EFAULT;
    }
    if (newp)
        memcpy(host, tmp, strlen(tmp) + 1);
    return oldp && len > avail ? -ENOMEM : 0;
}
