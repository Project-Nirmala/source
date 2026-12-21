#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fbcon.h>
#include <limine.h>
#include <mm.h>

uint64_t hhdm_offset;
static uint32_t *screen;
void *vmm_map_mmio(uint64_t pa, size_t len) { (void)pa; (void)len; return screen; }
void *vmm_map_mmio_wc(uint64_t pa, size_t len) { (void)pa; (void)len; return screen; }
void *kzalloc(size_t n) { return calloc(1, n); }
void *kmalloc(size_t n) { return malloc(n); }
void kfree(void *p) { free(p); }
void kprintf(const char *f, ...) { (void)f; }
void panic(const char *f, ...) { (void)f; abort(); }
void cpu_sfence(void) { }

#define W 640
#define H 400
#define FG 0x00AAAAAAu
#define BG 0x00000000u
static int fails;
#define T(c, msg) do { if (!(c)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); fails++; } } while (0)
static void puts_(const char *s) { while (*s) fbcon_putc(*s++); fbcon_sync(); }

static int cell_matches(int col, int row, char c, uint32_t fg, uint32_t bg)
{
    const uint8_t *g = font8x16[c - 0x20];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 8; x++) {
            uint32_t want = (g[y] & (0x80 >> x)) ? fg : bg;
            if (screen[(row * 16 + y) * W + col * 8 + x] != want) return 0;
        }
    return 1;
}
static int cell_blank(int col, int row)
{
    for (int y = 0; y < 14; y++) for (int x = 0; x < 8; x++) if (screen[(row * 16 + y) * W + col * 8 + x] != BG) return 0;
    return 1;
}
static void dump(int rows, int cols)
{
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            int on = 0; for (int y = 0; y < 14; y++) for (int x = 0; x < 8; x++) if (screen[(r * 16 + y) * W + c * 8 + x] != BG) on++;
            putchar(on == 0 ? ' ' : on > 40 ? '#' : '+');
        }
        putchar('\n');
    }
}

int main(void)
{
    screen = calloc(W * H, 4);
    static struct limine_framebuffer f = { .width = W, .height = H, .pitch = W * 4, .bpp = 32, .red_mask_size = 8, .red_mask_shift = 16,
                                           .green_mask_size = 8, .green_mask_shift = 8, .blue_mask_size = 8, .blue_mask_shift = 0 };
    static struct limine_framebuffer *list[1] = { &f };
    static struct limine_framebuffer_response resp = { .framebuffer_count = 1 };
    f.address = screen; resp.framebuffers = list;

    puts_("early boot line\r\n");
    fbcon_init(&resp);
    T(cell_matches(0, 0, 'e', FG, BG) && cell_matches(14, 0, 'e', FG, BG), "early output replayed after init");

    puts_("\x1b[2J\x1b[H");
    T(cell_blank(0, 0) && cell_blank(14, 0), "ESC[2J clears the screen");
    puts_("Hi!");
    T(cell_matches(0, 0, 'H', FG, BG) && cell_matches(1, 0, 'i', FG, BG) && cell_matches(2, 0, '!', FG, BG), "text drawn from the font");
    puts_("\x1b[3;5HX");
    T(cell_matches(4, 2, 'X', FG, BG), "ESC[3;5H positions the cursor (row 3, col 5)");
    puts_("\x1b[7mR\x1b[0mN");
    T(cell_matches(5, 2, 'R', BG, FG) && cell_matches(6, 2, 'N', FG, BG), "reverse video swaps colours until reset");
    puts_("\x1b[1;5HZZZZ\x1b[1;7H\x1b[K");
    T(cell_matches(4, 0, 'Z', FG, BG) && cell_matches(5, 0, 'Z', FG, BG) && cell_blank(6, 0) && cell_blank(7, 0), "ESC[K erases to end of line");
    puts_("\x1b[2;1Hab\b\b \b");
    T(cell_blank(0, 1), "backspace-space-backspace erases");
    puts_("\x1b[31mred\x1b[0m");
    puts_("\x1b[?25l");
    puts_("\x1b[?25h");

    puts_("\x1b[2J\x1b[H");
    for (int i = 0; i < 30; i++) { char b[8]; snprintf(b, sizeof b, "%02d\r\n", i); puts_(b); }
    T(cell_matches(0, 0, '0', FG, BG) && cell_matches(1, 0, '6', FG, BG), "after scrolling the top row shows line 06");
    T(cell_matches(0, 23, '2', FG, BG) && cell_matches(1, 23, '9', FG, BG), "last printed line is just above the cursor row");
    T(cell_blank(0, 24), "bottom row is blank after the final newline");

    puts_("\x1b[2J\x1b[H");
    for (int i = 0; i < 82; i++) fbcon_putc('a' + i % 26);
    fbcon_sync();
    T(cell_matches(79, 0, 'a' + 79 % 26, FG, BG) && cell_matches(0, 1, 'a' + 80 % 26, FG, BG) && cell_matches(1, 1, 'a' + 81 % 26, FG, BG), "text wraps at the right edge");

    puts_("junk\x1b[?1049h");
    T(cell_blank(0, 0) && cell_blank(0, 1), "ESC[?1049h clears the screen");
    puts_("full-screen app\x1b[?1049l\x1b[20;1H");
    T(cell_matches(0, 0, 'a', FG, BG) && cell_matches(2, 1, 'j', FG, BG) && cell_matches(5, 1, 'k', FG, BG), "ESC[?1049l restores the old screen");

    /* scroll region: only rows 2..4 move */
    puts_("\x1b[2J\x1b[HT\x1b[2;1Ha\r\nb\r\nc\x1b[5;1HB\x1b[2;4r\x1b[4;1H\n\x1b[r\x1b[20;1H");
    T(cell_matches(0, 0, 'T', FG, BG) && cell_matches(0, 1, 'b', FG, BG) && cell_matches(0, 2, 'c', FG, BG) &&
      cell_blank(0, 3) && cell_matches(0, 4, 'B', FG, BG), "scroll region leaves other rows alone");

    /* cursor: underline at the current cell only, and it follows movement */
    puts_("\x1b[2J\x1b[10;10H");
    T(screen[(9 * 16 + 15) * W + 9 * 8] == 0x00FFFFFFu, "cursor drawn");
    puts_("\x1b[11;10H");
    T(screen[(9 * 16 + 15) * W + 9 * 8] == BG && screen[(10 * 16 + 15) * W + 9 * 8] == 0x00FFFFFFu, "cursor moves");

    fbcon_set_pointer(3, 3, true);
    T(screen[(3 * 16) * W + 3 * 8] != BG, "pointer drawn");
    fbcon_set_pointer(4, 3, true);
    T(screen[(3 * 16) * W + 3 * 8] == BG && screen[(3 * 16) * W + 4 * 8] != BG, "pointer moves");
    fbcon_set_pointer(4, 3, false);
    fbcon_set_selection(0, 1);
    T(screen[0] != BG, "selection drawn");
    puts_("x");
    T(screen[0] == BG && !fbcon_selection_active(), "output drops the selection");

    /* once the timer runs, bursts are coalesced until the next ticks */
    fbcon_tick();
    puts_("\x1b[2J\x1b[H");
    fbcon_putc('Q');
    fbcon_flush();
    T(cell_blank(0, 0), "repaint deferred right after a paint");
    fbcon_tick();
    fbcon_tick();
    T(cell_matches(0, 0, 'Q', FG, BG), "timer tick paints pending output");

    fbcon_gfx(true);
    memset(screen, 0x5A, W * H * 4);
    fbcon_gfx(false);
    T(cell_matches(0, 0, 'Q', FG, BG) && cell_blank(20, 20), "console restored after graphics mode");

    puts_("\x1b[2J\x1b[HNirmalaSYS Starting!\r\n[ok] disk: none\r\n");
    dump(3, 36);
    printf(fails ? "fbcon: %d FAILURES\n" : "fbcon: all tests passed\n", fails);
    return fails != 0;
}
