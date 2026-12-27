/*
 * Copyright (c) 1999, 2000 Constantine Sapuntzakis
 *
 * Author:	Constantine Sapuntzakis <csapuntz@stanford.edu>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote
 *    products derived from this software without specific prior written
 *    permission.
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS ``AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT
 * OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
 * LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE
 * USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.  */

#include <ac97.h>
#include <audio_if.h>
#include <io.h>

#define AC97_REG_RESET              0x00
#define AC97_REG_MASTER_VOLUME      0x02
#define AC97_REG_PCMOUT_VOLUME      0x18
#define AC97_REG_MIC_VOLUME         0x0e
#define AC97_REG_RECORD_SELECT      0x1a
#define AC97_REG_RECORD_GAIN        0x1c
#define AC97_REG_PCM_LR_ADC_RATE    0x32
#define AC97_REG_POWER              0x26
#define AC97_REG_EXT_AUDIO_ID       0x28
#define AC97_REG_EXT_AUDIO_CTRL     0x2a
#define AC97_REG_PCM_FRONT_DAC_RATE 0x2c
#define   AC97_EXT_AUDIO_VRA        0x0001
#define AC97_MUTE                   0x8000
#define AC97_SINGLE_RATE            48000

static uint16_t ac97_read(struct ac97_codec *c, uint8_t reg)
{
    return c->read(c->cookie, reg);
}

static void ac97_write(struct ac97_codec *c, uint8_t reg, uint16_t val)
{
    c->write(c->cookie, reg, val);
}

void ac97_set_volume(struct ac97_codec *c, int port, unsigned left, unsigned right)
{
    bool pcm = port == AUDIO_PORT_PCM;
    unsigned l = pcm ? 8 + (100 - left) * 23 / 100 : (100 - left) * 31 / 100;
    unsigned r = pcm ? 8 + (100 - right) * 23 / 100 : (100 - right) * 31 / 100;
    uint8_t reg = pcm ? AC97_REG_PCMOUT_VOLUME : AC97_REG_MASTER_VOLUME;
    uint16_t val;

    if (port == AUDIO_PORT_REC) {
        reg = AC97_REG_RECORD_GAIN;
        l = left * 15 / 100;
        r = right * 15 / 100;
    }
    val = (uint16_t)(l << 8 | r);
    if (!left && !right)
        val |= AC97_MUTE;
    ac97_write(c, reg, val);
}

unsigned ac97_set_rate(struct ac97_codec *c, int dir, unsigned rate)
{
    uint8_t reg = dir == AUDIO_RECORD ? AC97_REG_PCM_LR_ADC_RATE : AC97_REG_PCM_FRONT_DAC_RATE;

    if (!c->vra)
        return AC97_SINGLE_RATE;
    if (rate < 8000)
        rate = 8000;
    if (rate > AC97_SINGLE_RATE)
        rate = AC97_SINGLE_RATE;
    ac97_write(c, reg, (uint16_t)rate);
    return ac97_read(c, reg);
}

int ac97_attach(struct ac97_codec *c)
{
    uint16_t id;
    int i;

    ac97_write(c, AC97_REG_RESET, 0);
    for (i = 0; (ac97_read(c, AC97_REG_POWER) & 0x0f) != 0x0f; i++) {
        if (i == 100000)
            break;
        io_wait();
    }
    id = ac97_read(c, AC97_REG_EXT_AUDIO_ID);
    if (id == 0xffff && ac97_read(c, AC97_REG_POWER) == 0xffff)
        return -1;
    c->vra = id != 0xffff && (id & AC97_EXT_AUDIO_VRA);
    if (c->vra)
        ac97_write(c, AC97_REG_EXT_AUDIO_CTRL,
                   ac97_read(c, AC97_REG_EXT_AUDIO_CTRL) | AC97_EXT_AUDIO_VRA);
    ac97_write(c, AC97_REG_MIC_VOLUME, AC97_MUTE);
    ac97_write(c, AC97_REG_RECORD_SELECT, 0);
    return 0;
}
