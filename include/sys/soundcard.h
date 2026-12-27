/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright by Hannu Savolainen 1993 / 4Front Technologies 1993-2006
 * Modified for the new FreeBSD sound driver by Luigi Rizzo, 1997
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above
 *    copyright notice, this list of conditions and the following
 *    disclaimer in the documentation and/or other materials provided
 *    with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS''
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
 * PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR
 * OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF
 * USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _SYS_SOUNDCARD_H
#define _SYS_SOUNDCARD_H

#define SOUND_VERSION           0x040000

#define _SIOC_VOID              0x20000000UL
#define _SIOC_OUT               0x40000000UL
#define _SIOC_IN                0x80000000UL
#define _SIOC(dir, g, n, len)   ((dir) | (((unsigned long)(len) & 0x1fff) << 16) | ((g) << 8) | (n))
#define _SIO(g, n)              _SIOC(_SIOC_VOID, g, n, 0)
#define _SIOR(g, n, t)          _SIOC(_SIOC_OUT, g, n, sizeof(t))
#define _SIOW(g, n, t)          _SIOC(_SIOC_IN, g, n, sizeof(t))
#define _SIOWR(g, n, t)         _SIOC(_SIOC_IN | _SIOC_OUT, g, n, sizeof(t))

#define AFMT_QUERY              0x00000000
#define AFMT_MU_LAW             0x00000001
#define AFMT_A_LAW              0x00000002
#define AFMT_IMA_ADPCM          0x00000004
#define AFMT_U8                 0x00000008
#define AFMT_S16_LE             0x00000010
#define AFMT_S16_BE             0x00000020
#define AFMT_S8                 0x00000040
#define AFMT_U16_LE             0x00000080
#define AFMT_U16_BE             0x00000100
#define AFMT_S16_NE             AFMT_S16_LE

typedef struct audio_buf_info {
    int fragments;
    int fragstotal;
    int fragsize;
    int bytes;
} audio_buf_info;

#define SNDCTL_DSP_HALT         _SIO('P', 0)
#define SNDCTL_DSP_RESET        SNDCTL_DSP_HALT
#define SNDCTL_DSP_SYNC         _SIO('P', 1)
#define SNDCTL_DSP_SPEED        _SIOWR('P', 2, int)
#define SNDCTL_DSP_STEREO       _SIOWR('P', 3, int)
#define SNDCTL_DSP_GETBLKSIZE   _SIOR('P', 4, int)
#define SNDCTL_DSP_SETFMT       _SIOWR('P', 5, int)
#define SNDCTL_DSP_CHANNELS     _SIOWR('P', 6, int)
#define SNDCTL_DSP_POST         _SIO('P', 8)
#define SNDCTL_DSP_SETFRAGMENT  _SIOWR('P', 10, int)
#define SNDCTL_DSP_GETFMTS      _SIOR('P', 11, int)
#define SNDCTL_DSP_GETOSPACE    _SIOR('P', 12, audio_buf_info)
#define SNDCTL_DSP_GETISPACE    _SIOR('P', 13, audio_buf_info)
#define SNDCTL_DSP_NONBLOCK     _SIO('P', 14)
#define SNDCTL_DSP_GETCAPS      _SIOR('P', 15, int)
#define SNDCTL_DSP_GETODELAY    _SIOR('P', 23, int)
#define SNDCTL_DSP_SAMPLESIZE   SNDCTL_DSP_SETFMT

#define PCM_CAP_DUPLEX          0x00000100
#define PCM_CAP_BATCH           0x00000400

#define SOUND_MIXER_VOLUME      0
#define SOUND_MIXER_PCM         4
#define SOUND_MIXER_MIC         7
#define SOUND_MIXER_RECLEV      11
#define SOUND_MIXER_RECSRC      0xff
#define SOUND_MIXER_DEVMASK     0xfe
#define SOUND_MIXER_RECMASK     0xfd
#define SOUND_MIXER_CAPS        0xfc
#define SOUND_MIXER_STEREODEVS  0xfb

#define SOUND_MASK_VOLUME       (1 << SOUND_MIXER_VOLUME)
#define SOUND_MASK_PCM          (1 << SOUND_MIXER_PCM)

#define SOUND_MASK_MIC          (1 << SOUND_MIXER_MIC)
#define SOUND_MASK_RECLEV       (1 << SOUND_MIXER_RECLEV)

#define MIXER_READ(dev)         _SIOR('M', dev, int)
#define MIXER_WRITE(dev)        _SIOWR('M', dev, int)

#define SOUND_MIXER_READ_VOLUME     MIXER_READ(SOUND_MIXER_VOLUME)
#define SOUND_MIXER_READ_PCM        MIXER_READ(SOUND_MIXER_PCM)
#define SOUND_MIXER_READ_DEVMASK    MIXER_READ(SOUND_MIXER_DEVMASK)
#define SOUND_MIXER_READ_STEREODEVS MIXER_READ(SOUND_MIXER_STEREODEVS)
#define SOUND_MIXER_WRITE_VOLUME    MIXER_WRITE(SOUND_MIXER_VOLUME)
#define SOUND_MIXER_WRITE_PCM       MIXER_WRITE(SOUND_MIXER_PCM)

#define OSS_GETVERSION          _SIOR('M', 118, int)

#endif
