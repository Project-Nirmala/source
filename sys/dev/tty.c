#include <tty.h>
#include <proc.h>
#include <serial.h>
#include <kern.h>
#include <fbcon.h>
#include <uaccess.h>
#include <sys/termios.h>
#include <sys/errno.h>

#define SIGINT   2
#define SIGQUIT  3
#define SIGTSTP  20
#define SIGTTIN  21
#define SIGWINCH 28

struct tty vt_ttys[NVT];

static unsigned short ser_rows, ser_cols;

void tty_set_winsize(unsigned short rows, unsigned short cols)
{
    ser_rows = rows;
    ser_cols = cols;
}

bool tty_out_put(struct tty *t, uint8_t c)
{
    size_t need = (c == '\n' && (t->t.c_oflag & OPOST) && (t->t.c_oflag & ONLCR)) ? 2 : 1;

    if (TTY_OSIZE - t->out_count < need)
        return false;
    if (need == 2) {
        t->out[(t->out_head + t->out_count) % TTY_OSIZE] = '\r';
        t->out_count++;
    }
    t->out[(t->out_head + t->out_count) % TTY_OSIZE] = c;
    t->out_count++;
    return true;
}

static void emit(struct tty *t, uint8_t c)
{
    if (t->is_pty)
        tty_out_put(t, c);
    else if (!t->vt)
        serial_putc((char)c);
    else {
        if (c == '\n') {
            if (t->t.c_oflag & OPOST) {
                if (t->t.c_oflag & ONLCR) {
                    fbcon_vt_putc(t->vt, '\r');
                }
            }
        }
        fbcon_vt_putc(t->vt, (char)c);
    }
}

static void echo_char(struct tty *t, uint8_t c)
{
    if (t->t.c_lflag & ECHO)
        emit(t, c);
}

static void echo_erase(struct tty *t)
{
    if (t->t.c_lflag & ECHO) {
        emit(t, '\b');
        emit(t, ' ');
        emit(t, '\b');
    }
}

static void erase_one(struct tty *t)
{
    while (t->line_len > 1 && (t->line[t->line_len - 1] & 0xC0) == 0x80)
        t->line_len--;
    t->line_len--;
    echo_erase(t);
}

static void q_push(struct tty *t, uint8_t c)
{
    if (t->q_count < TTY_QSIZE) {
        t->q[(t->q_head + t->q_count) % TTY_QSIZE] = c;
        t->q_count++;
    }
}

static uint8_t q_pop(struct tty *t)
{
    uint8_t c = t->q[t->q_head];

    t->q_head = (t->q_head + 1) % TTY_QSIZE;
    t->q_count--;
    return c;
}

static void commit_line(struct tty *t)
{
    size_t i;

    for (i = 0; i < t->line_len; i++)
        q_push(t, t->line[i]);
    t->line_len = 0;
    proc_wakeup(t);
}

void tty_reset(struct tty *t, bool is_pty)
{
    memset(t, 0, sizeof(*t));
    t->is_pty = is_pty;
    t->t.c_iflag = ICRNL;
    t->t.c_oflag = OPOST | ONLCR;
    t->t.c_cflag = B115200 | CS8 | CREAD;
    t->t.c_lflag = ISIG | ICANON | ECHO | ECHOE | ECHOK;
    t->t.c_cc[VINTR]  = 0x03;
    t->t.c_cc[VQUIT]  = 0x1C;
    t->t.c_cc[VERASE] = 0x7F;
    t->t.c_cc[VKILL]  = 0x15;
    t->t.c_cc[VEOF]   = 0x04;
    t->t.c_cc[VSUSP]  = 0x1A;
    t->t.c_cc[VTIME]  = 0;
    t->t.c_cc[VMIN]   = 1;
}

void tty_init(void)
{
    int i;

    for (i = 0; i < NVT; i++) {
        tty_reset(&vt_ttys[i], false);
        vt_ttys[i].vt = i;
    }
}

static bool esc_filtered(struct tty *t, uint8_t c)
{
    if (t->esc_state == 0) {
        if (c != 0x1B)
            return false;
        t->esc_state = 1;
        return true;
    }
    if (t->esc_state == 1) {
        t->esc_state = 0;
        if (c == '[' || c == 'O') {
            t->esc_state = 2;
            return true;
        }
        return false;
    }
    if (c >= 0x40 && c <= 0x7E)
        t->esc_state = 0;
    return true;
}

void tty_receive(struct tty *t, uint8_t c)
{
    uint32_t lf = t->t.c_lflag;

    if (c == '\r' && (t->t.c_iflag & ICRNL))
        c = '\n';

    if ((lf & ISIG) && c && (c == t->t.c_cc[VINTR] || c == t->t.c_cc[VQUIT])) {
        bool quit = c == t->t.c_cc[VQUIT];

        if (lf & ECHO) {
            emit(t, '^');
            emit(t, quit ? '\\' : 'C');
            emit(t, '\n');
        }
        t->line_len = 0;
        if (t->fg_pgrp > 0)
            proc_signal_pgrp(t->fg_pgrp, quit ? SIGQUIT : SIGINT);
        proc_wakeup(t);
        return;
    }

    if ((lf & ISIG) && c && c == t->t.c_cc[VSUSP]) {
        if (lf & ECHO) {
            emit(t, '^');
            emit(t, 'Z');
            emit(t, '\n');
        }
        t->line_len = 0;
        if (t->fg_pgrp > 0)
            proc_signal_pgrp(t->fg_pgrp, SIGTSTP);
        return;
    }

    if (!(lf & ICANON)) {
        t->esc_state = 0;
        q_push(t, c);
        echo_char(t, c);
        proc_wakeup(t);
        return;
    }

    if (!t->is_pty && esc_filtered(t, c))
        return;

    if (c == t->t.c_cc[VERASE] || c == 0x08) {
        if (t->line_len > 0)
            erase_one(t);
    } else if (c == t->t.c_cc[VKILL]) {
        while (t->line_len > 0)
            erase_one(t);
    } else if (c == t->t.c_cc[VEOF]) {
        if (t->line_len == 0) {
            t->eof_pending = true;
            proc_wakeup(t);
        } else {
            commit_line(t);
        }
    } else if (c == '\n') {
        echo_char(t, '\n');
        t->line[t->line_len++] = '\n';
        commit_line(t);
    } else if (c == '\t' || (c >= 0x20 && c < 0x7F) || (t->is_pty && c >= 0x80)) {
        if (t->line_len < TTY_LINE_MAX - 1) {
            t->line[t->line_len++] = c;
            echo_char(t, c);
        }
    }
}

long tty_read_on(struct tty *t, void *buf, size_t n)
{
    uint8_t *out = buf;
    size_t got = 0;

    if (n == 0)
        return 0;

    for (;;) {
        int access;

        sig_stop_pending(curproc);
        if (sig_ready(curproc))
            return -EINTR;
        access = proc_tty_access(t->fg_pgrp);
        if (access < 0)
            return access;
        if (access) {
            proc_signal_pgrp(curproc->pgid ? curproc->pgid : curproc->pid, SIGTTIN);
            continue;
        }
        if (t->q_count > 0)
            break;
        if (t->eof_pending) {
            t->eof_pending = false;
            return 0;
        }
        if (t->hungup)
            return 0;
        if (!(t->t.c_lflag & ICANON) && t->t.c_cc[VMIN] == 0)
            return 0;
        proc_wait_on(t);
    }

    while (got < n && t->q_count > 0) {
        uint8_t c = q_pop(t);

        out[got++] = c;
        if ((t->t.c_lflag & ICANON) && c == '\n')
            break;
    }
    proc_wakeup(t);
    return (long)got;
}

long tty_ioctl_on(struct tty *t, uint64_t req, uint64_t arg)
{
    struct termios nt;
    struct winsize ws;
    int pid;
    int avail;
    uint8_t byte;

    switch (req) {
    case TIOCSTI:
        if (curproc->euid != 0)
            return -EPERM;
        if (copy_from_user(&byte, arg, sizeof(byte)) < 0)
            return -EFAULT;
        tty_receive(t, byte);
        return 0;
    case FIONREAD:
        avail = (int)t->q_count;
        return copy_to_user(arg, &avail, sizeof(avail));
    case TCGETS:
        return copy_to_user(arg, &t->t, sizeof(t->t));
    case TCSETS:
    case TCSETSW:
    case TCSETSF:
        if (copy_from_user(&nt, arg, sizeof(nt)) < 0)
            return -EFAULT;
        if ((t->t.c_lflag & ICANON) && !(nt.c_lflag & ICANON))
            commit_line(t);
        if (req == TCSETSF) {
            t->q_count = 0;
            t->line_len = 0;
        }
        t->t = nt;
        return 0;
    case TIOCGPGRP:
        pid = t->fg_pgrp;
        return copy_to_user(arg, &pid, sizeof(pid));
    case TIOCSPGRP:
        if (copy_from_user(&pid, arg, sizeof(pid)) < 0)
            return -EFAULT;
        if (pid < 0)
            return -EINVAL;
        t->fg_pgrp = pid;
        return 0;
    case TIOCSCTTY:
        if (curproc->sid != curproc->pid)
            return -EPERM;
        curproc->ctty = t;
        t->fg_pgrp = curproc->pgid;
        return 0;
    case TIOCGWINSZ:
        ws.ws_row = 24;
        ws.ws_col = 80;
        if (t->is_pty) {
            ws.ws_row = t->rows;
            ws.ws_col = t->cols;
        } else if (!t->vt && ser_rows && ser_cols) {
            ws.ws_row = ser_rows;
            ws.ws_col = ser_cols;
        }
        if (t->vt && fbcon_rows() > 0) {
            ws.ws_row = (unsigned short)fbcon_rows();
            ws.ws_col = (unsigned short)fbcon_cols();
        }
        if (!t->is_pty && !t->vt && fbcon_rows() > 0 && (!ser_rows || (unsigned)fbcon_rows() < ws.ws_row)) {
            ws.ws_row = (unsigned short)fbcon_rows();
            if (!ser_cols || (unsigned)fbcon_cols() < ws.ws_col)
                ws.ws_col = (unsigned short)fbcon_cols();
        }
        if (t->rows && t->cols) {
            ws.ws_row = t->rows;
            ws.ws_col = t->cols;
        }
        ws.ws_xpixel = 0;
        ws.ws_ypixel = 0;
        return copy_to_user(arg, &ws, sizeof(ws));
    case TIOCSWINSZ:
        if (copy_from_user(&ws, arg, sizeof(ws)) < 0)
            return -EFAULT;
        if (ws.ws_row < 1 || ws.ws_col < 1)
            return -EINVAL;
        t->rows = ws.ws_row;
        t->cols = ws.ws_col;
        if (t->fg_pgrp > 0)
            proc_signal_pgrp(t->fg_pgrp, SIGWINCH);
        return 0;
    default:
        return -ENOTTY;
    }
}

void tty_input(uint8_t c)
{
    tty_receive(&console_tty, c);
    fbcon_flush();
}

long tty_write_on(struct tty *t, const void *buf, size_t n)
{
    const char *p = buf;
    size_t i;

    int which = t->vt;
    char ch;

    i = 0;
    while (i < n) {
        ch = p[i];
        i++;

        if (which == 0) {
            serial_putc(ch);
        } else {
            if (ch == '\n') {
                if (t->t.c_oflag & OPOST) {
                    if (t->t.c_oflag & ONLCR) {
                        fbcon_vt_putc(which, '\r');
                    }
                }
            }
            fbcon_vt_putc(which, ch);
        }
    }
    fbcon_flush();
    return (long)n;
}
