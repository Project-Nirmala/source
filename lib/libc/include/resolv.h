#ifndef _LIBC_RESOLV_H
#define _LIBC_RESOLV_H

#include <stddef.h>
#include <stdint.h>

#define b64_ntop __b64_ntop
#define b64_pton __b64_pton

int b64_ntop(unsigned char const *src, size_t srclength, char *target, size_t targsize);
int b64_pton(char const *src, unsigned char *target, size_t targsize);

#endif
