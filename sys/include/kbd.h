#ifndef _NIRMALA_KBD_H
#define _NIRMALA_KBD_H

#include <vfs.h>

/* Select a keyboard layout by name ("us", "dvorak", "colemak"). 0 or -ENOENT. */
int kbd_set_map(const char *name);

extern struct vnode kbd_vnode;

#endif
