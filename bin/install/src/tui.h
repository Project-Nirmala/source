#ifndef INSTALL_TUI_H
#define INSTALL_TUI_H

enum {
    TUI_BASE,
    TUI_SEL,
    TUI_TITLE,
    TUI_ERR,
    TUI_OK,
    TUI_BOLD,
    TUI_BAR
};

enum {
    TUI_UP = 1000,
    TUI_DOWN,
    TUI_LEFT,
    TUI_RIGHT,
    TUI_NONE
};

int tui_open(void);
void tui_close(void);
void tui_size(int *rows, int *cols);
void tui_origin(int y, int x);
void tui_style(int style);
void tui_fill(int y, int x, int h, int w);
void tui_box(int y, int x, int h, int w);
void tui_at(int y, int x, const char *fmt, ...);
void tui_abs(int y, int x, const char *fmt, ...);
void tui_putc(int c);
void tui_cursor(int on);
void tui_flush(void);
int tui_key(void);

#endif
