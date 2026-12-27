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

/* Only network sockets depend on net_poll() to make progress. */
static int poll_wants_net(const struct upollfd *p, uint64_t n)
{
    uint64_t i;

    for (i = 0; i < n; i++) {
        struct file *f = p[i].fd < 0 ? NULL : fd_get(p[i].fd);

        if (f && sock_is_inet(f->vn))
            return 1;
    }
    return 0;
}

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
    int ready = 0, k, spin;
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
    /*
     * We hold the big kernel lock with interrupts off, so spinning cannot
     * make a pipe, tty or unix socket ready. It only stalls the other CPUs.
     */
    spin = timeout != 0 && poll_wants_net(p, nfds) ? POLL_SPIN : 1;
    for (;;) {
        for (k = 0; k < spin; k++) {
            net_poll();
            ready = poll_scan(p, nfds);
            if (ready)
                break;
            cpu_pause();
        }
        if (ready || timeout == 0)
            break;
        if (sig_ready(curproc)) {
            kfree(p);
            return -EINTR;
        }
        if (timeout > 0 && pit_ticks() >= deadline)
            break;
        proc_poll_sleep();
    }
    r = nfds && copy_to_user(fds_uva, p, nfds * sizeof(*p)) < 0 ? -EFAULT : ready;
    kfree(p);
    return r;
}
