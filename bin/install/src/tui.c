#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "tui.h"

static struct termios saved;
static int opened, org_y, org_x;
static char buf[4096];
static size_t used;

#define MAX_ROWS 100
#define MAX_COLS 256

struct cell {
    char ch;
    unsigned char style;
};

static struct cell want[MAX_ROWS][MAX_COLS], shown[MAX_ROWS][MAX_COLS];
static int scr_rows = 25, scr_cols = 80, cur_y, cur_x, cur_style, full = 1;

static const char *const styles[] = {
    "\033[0;37;44m",
    "\033[0;30;46m",
    "\033[0;1;33;44m",
    "\033[0;1;31;44m",
    "\033[0;1;32;44m",
    "\033[0;1;37;44m",
    "\033[0;7m"
};

static void drain(void)
{
    size_t off = 0;

    while (off < used) {
        ssize_t n = write(1, buf + off, used - off);

        if (n <= 0)
            break;
        off += (size_t)n;
    }
    used = 0;
}

static void out(const char *s, size_t n)
{
    if (n > sizeof(buf))
        n = sizeof(buf);
    if (used + n > sizeof(buf))
        drain();
    memcpy(buf + used, s, n);
    used += n;
}

static void outs(const char *s)
{
    out(s, strlen(s));
}

static void move(int y, int x)
{
    char tmp[24];
    int n = snprintf(tmp, sizeof(tmp), "\033[%d;%dH", y + 1, x + 1);

    out(tmp, (size_t)n);
}

void tui_flush(void)
{
    int y, x, at_y = -1, at_x = -1, style = -1;

    if (full) {
        outs(styles[0]);
        outs("\033[2J");
        memset(shown, 0, sizeof(shown));
        full = 0;
    }
    for (y = 0; y < scr_rows; y++)
        for (x = 0; x < scr_cols; x++) {
            struct cell c = want[y][x];

            if (!c.ch || (c.ch == shown[y][x].ch && c.style == shown[y][x].style))
                continue;
            if (y != at_y || x != at_x)
                move(y, x);
            if (c.style != style) {
                style = c.style;
                outs(styles[style]);
            }
            out(&c.ch, 1);
            shown[y][x] = c;
            at_y = y;
            at_x = x + 1;
        }
    if (cur_y < scr_rows && cur_x < scr_cols)
        move(cur_y, cur_x);
    drain();
}

void tui_putc(int c)
{
    if (cur_y >= 0 && cur_y < scr_rows && cur_x >= 0 && cur_x < scr_cols) {
        want[cur_y][cur_x].ch = c >= 32 && c < 127 ? (char)c : ' ';
        want[cur_y][cur_x].style = (unsigned char)cur_style;
    }
    cur_x++;
}

static void vat(int y, int x, const char *fmt, va_list ap)
{
    char tmp[512];
    int i;

    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    cur_y = y;
    cur_x = x;
    for (i = 0; tmp[i]; i++)
        tui_putc((unsigned char)tmp[i]);
}

int tui_open(void)
{
    struct termios t;

    if (tcgetattr(0, &saved) < 0)
        return -1;
    t = saved;
    t.c_lflag &= ~(unsigned)(ICANON | ECHO | ISIG | IEXTEN);
    t.c_iflag &= ~(unsigned)(ICRNL | IXON);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(0, TCSAFLUSH, &t) < 0)
        return -1;
    opened = 1;
    full = 1;
    tui_cursor(0);
    return 0;
}

void tui_close(void)
{
    if (!opened)
        return;
    outs("\033[0m\033[2J\033[H");
    tui_cursor(1);
    drain();
    tcsetattr(0, TCSAFLUSH, &saved);
    opened = 0;
}

void tui_size(int *rows, int *cols)
{
    struct winsize ws;

    *rows = 25;
    *cols = 80;
    if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) {
        *rows = ws.ws_row < MAX_ROWS ? ws.ws_row : MAX_ROWS;
        *cols = ws.ws_col < MAX_COLS ? ws.ws_col : MAX_COLS;
    }
    if (*rows != scr_rows || *cols != scr_cols) {
        scr_rows = *rows;
        scr_cols = *cols;
        memset(want, 0, sizeof(want));
        full = 1;
    }
}

void tui_origin(int y, int x)
{
    org_y = y;
    org_x = x;
}

void tui_style(int style)
{
    cur_style = style;
}

void tui_fill(int y, int x, int h, int w)
{
    char line[256];
    int i, n = w < (int)sizeof(line) - 1 ? w : (int)sizeof(line) - 1;

    memset(line, ' ', (size_t)n);
    line[n] = 0;
    for (i = 0; i < h; i++)
        tui_at(y + i, x, "%s", line);
}

void tui_box(int y, int x, int h, int w)
{
    char line[256];
    int i, n = w - 2 < (int)sizeof(line) - 1 ? w - 2 : (int)sizeof(line) - 1;

    memset(line, '-', (size_t)n);
    line[n] = 0;
    tui_at(y, x, "+%s+", line);
    tui_at(y + h - 1, x, "+%s+", line);
    for (i = 1; i < h - 1; i++) {
        tui_at(y + i, x, "|");
        tui_at(y + i, x + w - 1, "|");
    }
}

void tui_at(int y, int x, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vat(y + org_y, x + org_x, fmt, ap);
    va_end(ap);
}

void tui_abs(int y, int x, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vat(y, x, fmt, ap);
    va_end(ap);
}

void tui_cursor(int on)
{
    outs(on ? "\033[?25h" : "\033[?25l");
}

static int next_byte(int wait_ms)
{
    struct pollfd p = { 0, POLLIN, 0 };
    unsigned char c;

    if (wait_ms >= 0 && poll(&p, 1, wait_ms) <= 0)
        return -1;
    if (read(0, &c, 1) != 1)
        return -2;
    return c;
}

int tui_key(void)
{
    int c, d;

    tui_flush();
    c = next_byte(-1);
    if (c == -2)
        return 27;
    if (c != 27)
        return c;
    d = next_byte(50);
    if (d != '[' && d != 'O')
        return 27;
    d = next_byte(50);
    switch (d) {
    case 'A': return TUI_UP;
    case 'B': return TUI_DOWN;
    case 'C': return TUI_RIGHT;
    case 'D': return TUI_LEFT;
    default: break;
    }
    while ((d >= '0' && d <= '9') || d == ';')
        d = next_byte(50);
    return TUI_NONE;
}
