#include "image.h"
#include <string.h>

static uint32_t length, expected_crc, written, reset_vector;

bool image_valid(void)
{
    const uint8_t *start = app_view(), *meta = start + APP_LIMIT;
    uint32_t n = get32(meta);
    return get32(meta+12) == APP_COMMIT && get32(meta+4) == ~n &&
           image_header(start, n) && image_crc(start, n) == get32(meta+8);
}

static bool zero_tail(const uint8_t *p, unsigned from)
{
    while (from < 64) if (p[from++]) return false;
    return true;
}

static uint8_t execute(const uint8_t *p, unsigned size)
{
    if (size != 64 || p[0] != 0xB5 || p[1] != 1) return FORMAT;
    if (p[3] == BEGIN) {
        uint32_t n = get32(p+4);
        if (!zero_tail(p,20)) return FORMAT;
        if (!image_header(p+12,n)) return RANGE;
        written = length = 0;
        if (!app_erase()) return FLASH_ERROR;
        reset_vector = get32(p+12);
        expected_crc = get32(p+8);
        length = n;
        return OK;
    }
    if (p[3] == DATA) {
        if (written >= length || get32(p+4) != written) return RANGE;
        unsigned chunk = length - written;
        if (chunk > 56) chunk = 56;
        if (!zero_tail(p,8+chunk)) return FORMAT;
        if (!written && (!image_header(p+8,length) || get32(p+8) != reset_vector)) return RANGE;
        if (!app_write(written, p+8, chunk)) {
            length = 0;
            return FLASH_ERROR;
        }
        written += chunk;
        return OK;
    }
    if (p[3] != FINISH || !zero_tail(p,4)) return FORMAT;
    if (!length || written != length) return RANGE;
    length = 0;
    if (image_crc(app_view(), written) != expected_crc) return BAD_CRC;
    uint8_t meta[16];
    manifest(meta, written, expected_crc);
    return app_write(APP_LIMIT, meta, sizeof(meta)) && image_valid() ? OK : FLASH_ERROR;
}

void update_report(const uint8_t *req, unsigned len, uint8_t reply[64])
{
    memset(reply, 0, 64);
    reply[0] = 0x5B;
    reply[1] = 1;
    reply[2] = len > 2 ? req[2] : 0;
    reply[3] = len > 3 ? req[3] : 0;
    reply[4] = execute(req,len);
    put32(reply+8, written);
}
