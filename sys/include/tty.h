#ifndef _NIRMALA_TTY_H
#define _NIRMALA_TTY_H

#include <types.h>
#include <sys/termios.h>

struct vnode;

#define TTY_LINE_MAX 255
#define TTY_QSIZE    1024
#define TTY_OSIZE    4096
#define NVT          6

struct tty {
    struct termios t;
    uint8_t        line[TTY_LINE_MAX + 1];
    size_t         line_len;
    uint8_t        q[TTY_QSIZE];
    size_t         q_head;
    size_t         q_count;
    bool           eof_pending;
    int            esc_state;
    int            fg_pgrp;
    unsigned short rows;
    unsigned short cols;
    bool           is_pty;
    int            vt;
    bool           hungup;
    uint8_t        out[TTY_OSIZE];
    size_t         out_head;
    size_t         out_count;
};

extern struct tty vt_ttys[NVT];
#define console_tty (vt_ttys[0])

void tty_reset(struct tty *t, bool is_pty);
void tty_receive(struct tty *t, uint8_t c);
long tty_read_on(struct tty *t, void *buf, size_t n);
long tty_ioctl_on(struct tty *t, uint64_t req, uint64_t arg);
bool tty_out_put(struct tty *t, uint8_t c);

void tty_init(void);
void tty_input(uint8_t c);
long tty_write_on(struct tty *t, const void *buf, size_t n);

void vt_input(uint8_t c);
void vt_switch(int n);
int  vt_active(void);
int  vt_current(void);
struct vnode *vt_vnode(int n);
void vt_register(void);

void kbd_init(void);
void serial_enable_rx(void);
void serial_probe_size(void);
void tty_set_winsize(unsigned short rows, unsigned short cols);
void pty_init(void);

#endif
