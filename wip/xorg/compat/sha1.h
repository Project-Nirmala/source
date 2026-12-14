#ifndef _NIR_SHA1_H
#define _NIR_SHA1_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint32_t state[5];
    uint64_t count;
    unsigned char buf[64];
} SHA1_CTX;
void SHA1Init(SHA1_CTX *c);
void SHA1Update(SHA1_CTX *c, const void *data, size_t len);
void SHA1Final(unsigned char digest[20], SHA1_CTX *c);
#endif
