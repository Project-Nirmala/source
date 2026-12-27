#ifndef _NIRMALA_AC97_H
#define _NIRMALA_AC97_H

#include <types.h>

struct ac97_codec {
    void     *cookie;
    uint16_t (*read)(void *cookie, uint8_t reg);
    void     (*write)(void *cookie, uint8_t reg, uint16_t val);
    bool     vra;
};

int      ac97_attach(struct ac97_codec *c);
unsigned ac97_set_rate(struct ac97_codec *c, int dir, unsigned rate);
void     ac97_set_volume(struct ac97_codec *c, int port, unsigned left, unsigned right);

#endif
