#ifndef _SYS_KBD_H
#define _SYS_KBD_H

/*
 * /dev/kbd delivers raw PS/2 set-1 scancode bytes (E0/E1 prefixes and
 * release bit 0x80 included). While raw mode is on, the keyboard no longer
 * feeds the console tty. Raw mode ends when the last descriptor is closed.
 */
#define NIR_KBDRAW 0x4B01UL /* arg: int *, 1 = raw on, 0 = off */

#endif
