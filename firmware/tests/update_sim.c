#include "update.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

/* Each child starts from pristine updater RAM. Only Flash survives its exit. */
enum { SLOT = 20480, LIMIT = 20464 };
static uint8_t *flash, image[LIMIT], sequence;
static bool erase_error, write_error, violation, power_cut;
static unsigned progress;
const uint8_t *app_view(void) { return flash; }
bool app_erase(void)
{
    if (erase_error) return false;
    memset(flash, 255, SLOT);
    return true;
}
bool app_write(uint32_t offset, const uint8_t *data, unsigned size)
{
    if (offset > SLOT || size > SLOT - offset) {
        violation = true;
        return false;
    }
    if (write_error) return false;
    for (unsigned i = 0; i < size; ++i) {
        if (power_cut && offset+i == SLOT-4) _exit(42);
        flash[offset+i] &= data[i];
    }
    return true;
}
static void le(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = n >> (8*i);
}
static bool exchange(uint8_t p[64], unsigned len, unsigned status, unsigned bytes)
{
    uint8_t reply[64] = {0};
    p[2] = ++sequence;
    update_report(p, len, reply);
    uint8_t want[12] = {0x5B, 1, sequence, p[3], status};
    le(want+8, bytes);
    fprintf(stderr, "cmd=%u expected=%u bytes=%u reply=", p[3], status, bytes);
    for (unsigned i = 0; i < 12; ++i) fprintf(stderr, "%02x", reply[i]);
    fputc('\n', stderr);
    progress = bytes;
    return !violation && !memcmp(want, reply, 5) && !memcmp(want+8, reply+8, 4);
}
static bool begin(uint32_t n, unsigned status, bool bad_crc)
{
    uint8_t req[64] = {0xB5,1,0,1};
    le(req+4,n);
    le(req+8,crc32(0,image,n <= LIMIT ? n : 0) ^ bad_crc);
    memcpy(req+12,image,8);
    return exchange(req,64,status,0) && !image_valid();
}
static bool data(unsigned offset, unsigned n, unsigned status)
{
    uint8_t req[64] = {0xB5,1,0,2};
    le(req+4,offset);
    memcpy(req+8,image+offset,n);
    return exchange(req,64,status,status ? progress : offset+n) && !image_valid();
}
static bool finish(unsigned status)
{
    uint8_t req[64] = {0xB5,1,0,3};
    return exchange(req,64,status,progress) && image_valid() == (status == 0);
}
static bool load(unsigned n, bool bad_crc)
{
    if (!begin(n,0,bad_crc)) return false;
    for (unsigned off = 0; off < n; off += 56) {
        if (!data(off,n-off < 56 ? n-off : 56,0)) return false;
    }
    return !memcmp(image,flash,n);
}
static bool sample(unsigned i)
{
    uint8_t req[64] = {0xB5,1,0,1};
    switch (i) {
    case 0:
        if (!exchange(req,63,1,0)) return false;
        req[0] ^= 1;
        return exchange(req,64,1,0);
    case 1:
        image[4] ^= 1;
        if (!begin(128,2,false)) return false;
        image[4] ^= 1;
        image[0] = 0;
        return begin(128,2,false);
    case 2:
        return begin(124,2,false) && begin(129,2,false) && begin(20468,2,false) &&
               begin(UINT32_MAX,2,false);
    case 3:
        return data(0,56,2) && begin(128,0,false) && data(56,56,2) &&
               data(0,56,0) && data(0,56,2) && finish(2);
    case 4:
        erase_error = true;
        if (!begin(128,3,false)) return false;
        erase_error = false;
        write_error = true;
        if (!begin(128,0,false) || !data(0,56,3)) return false;
        write_error = false;
        if (!load(128,false)) return false;
        write_error = true;
        return finish(3);
    case 5: return load(128,true) && finish(4);
    case 6: return begin(128,0,false) && data(0,56,0);
    case 7: return load(128,false);
    case 8: return load(128,false) && finish(0) && !memcmp(image,flash,128);
    case 9: return load(LIMIT,false) && finish(0) && !memcmp(image,flash,LIMIT);
    case 11:
        if (!load(128,false)) return false;
        power_cut = true;
        finish(0);
        return false;
    case 12:
        if (!begin(128,0,false) || !data(0,56,0) || !data(56,56,0)) return false;
        req[3] = 2;
        le(req+4,112);
        memcpy(req+8,image+112,16);
        req[24] = 1;
        return exchange(req,64,1,112) && !image_valid() && data(112,16,0) && finish(0);
    default:
        if (!load(128,false) || !finish(0)) return false;
        flash[42] = 0;
        return !image_valid();
    }
}
int main(void)
{
    flash = mmap(NULL,SLOT,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if (flash == MAP_FAILED) return 2;
    for (unsigned i = 0; i < LIMIT; ++i) image[i] = (uint8_t)(17*i+3);
    memcpy(image,"\x6f\x00\x00\x10" "AI01",8);
    bool result[13];
    for (unsigned i = 0; i < 13; ++i) {
        memset(flash,255,SLOT);
        fprintf(stderr,"sample=%u\n",i);
        pid_t child = fork();
        if (child < 0) return 2;
        if (!child) _exit(!image_valid() && sample(i) && !violation ? 0 : 1);
        int status;
        if (waitpid(child,&status,0) != child || !WIFEXITED(status)) return 2;
        bool valid = image_valid();
        fprintf(stderr,"sample=%u exit=%d cold_valid=%d\n",i,WEXITSTATUS(status),valid);
        result[i] = WEXITSTATUS(status) == (i == 11 ? 42 : 0) && valid == (i == 8 || i == 9 || i == 12);
    }
    munmap(flash,SLOT);
    printf("format=%d header=%d bounds=%d order=%d flash=%d crc=%d power=%d minimum=%d maximum=%d damage=%d\n",
           result[0] && result[12],result[1],result[2],result[3],result[4],result[5],result[6] && result[7] && result[11],
           result[8],result[9],result[10]);
    return 0;
}
