#include <proc.h>
#include <file.h>
#include <mm.h>
#include <kern.h>
#include <cpu.h>
#include <net.h>
#include <kpoll.h>
#include <uaccess.h>
#include <sys/errno.h>

#define POLL_MAX  1024
#define POLL_SPIN 200

struct upollfd {
    int32_t fd;
    int16_t events;
    int16_t revents;
};

static int poll_scan(struct upollfd *p, uint64_t n)
{
    uint64_t i;
    int ready = 0;

    for (i = 0; i < n; i++) {
        struct file *f;
        int rev;

        p[i].revents = 0;
        if (p[i].fd < 0)
            continue;
        f = fd_get(p[i].fd);
        if (!f) {
            p[i].revents = POLLNVAL;
            ready++;
            continue;
        }
        if (f->vn->ops && f->vn->ops->poll)
            rev = f->vn->ops->poll(f->vn, p[i].events);
        else
            rev = p[i].events & (POLLIN | POLLOUT);
        rev &= p[i].events | POLLERR | POLLHUP;
        p[i].revents = (int16_t)rev;
        if (rev)
            ready++;
    }
    return ready;
}

long sys_poll(uint64_t fds_uva, uint64_t nfds, int timeout)
{
    struct upollfd *p;
    uint64_t deadline = 0;
    int ready = 0, k;
    long r;

    if (nfds > POLL_MAX)
        return -EINVAL;
    p = kmalloc((nfds ? nfds : 1) * sizeof(*p));
    if (!p)
        return -ENOMEM;
    if (nfds && copy_from_user(p, fds_uva, nfds * sizeof(*p)) < 0) {
        kfree(p);
        return -EFAULT;
    }
    if (timeout > 0)
        deadline = pit_ticks() + ((uint64_t)timeout * pit_hz() + 999) / 1000;
    for (;;) {
        for (k = 0; k < POLL_SPIN; k++) {
            net_poll();
            ready = poll_scan(p, nfds);
            if (ready)
                break;
            __asm__ volatile("pause" : : : "memory");
        }
        if (ready || timeout == 0)
            break;
        if (curproc->pending_sig) {
            kfree(p);
            return -EINTR;
        }
        if (timeout > 0 && pit_ticks() >= deadline)
            break;
        proc_sleep_ticks(1);
    }
    r = nfds && copy_to_user(fds_uva, p, nfds * sizeof(*p)) < 0 ? -EFAULT : ready;
    kfree(p);
    return r;
}
