#pragma once
#include "update.h"

static inline uint32_t get32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = v >> (8*i);
}

static inline uint32_t image_crc(const uint8_t *p, uint32_t n)
{
    uint32_t crc = UINT32_MAX;
    while (n--) {
        crc ^= *p++;
        for (unsigned i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320U : 0);
    }
    return ~crc;
}

static inline bool image_header(const uint8_t *p, uint32_t n)
{
    /* RISC-V JAL x0,reset, then the board/layout identifier AI01. */
    return n >= 128 && n <= APP_LIMIT && !(n & 3) &&
           (get32(p) & 0xFFFU) == 0x06FU && get32(p+4) == 0x31304941U;
}

static inline void manifest(uint8_t *p, uint32_t n, uint32_t crc)
{
    put32(p, n);
    put32(p+4, ~n);
    put32(p+8, crc);
    put32(p+12, APP_COMMIT); /* programmed last */
}
