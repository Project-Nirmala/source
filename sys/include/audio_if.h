/*
 * Copyright (c) 1994 Havard Eidnes.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by the Computer Systems
 *	Engineering Group at Lawrence Berkeley Laboratory.
 * 4. Neither the name of the University nor of the Laboratory may be used
 *    to endorse or promote products derived from this software without
 *    specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 */

#ifndef _NIRMALA_AUDIO_IF_H
#define _NIRMALA_AUDIO_IF_H

#include <types.h>

#define AUDIO_BLKSZ       4096
#define AUDIO_NBLKS       32

#define AUDIO_PLAY        0
#define AUDIO_RECORD      1
#define AUDIO_NDIRS       2

#define AUDIO_PORT_MASTER 0
#define AUDIO_PORT_PCM    1
#define AUDIO_PORT_REC    2
#define AUDIO_NPORTS      3

struct audio_hw_if {
    unsigned (*set_rate)(void *hdl, int dir, unsigned rate);
    void    *(*buffer)(void *hdl, int dir);
    void     (*trigger)(void *hdl, int dir);
    void     (*halt)(void *hdl, int dir);
    unsigned (*position)(void *hdl, int dir);
    void     (*set_volume)(void *hdl, int port, unsigned left, unsigned right);
};

bool audio_present(void);
void audio_attach(const struct audio_hw_if *hw, void *hdl);
void audio_intr(void);

#endif
