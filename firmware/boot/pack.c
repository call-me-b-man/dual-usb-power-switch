/* Host-side factory image builder. No USB device access. */
#include "image.h"
#include <stdio.h>
#include <string.h>

static unsigned read_image(const char *path, uint8_t *dst, unsigned limit)
{
    FILE *f = fopen(path,"rb");
    if (!f) return 0;
    unsigned n = fread(dst,1,limit,f);
    if (fgetc(f) != EOF || ferror(f)) n = 0;
    fclose(f);
    return n;
}
int main(int argc, char **argv)
{
    static uint8_t rom[APP_OFFSET + APP_SLOT_SIZE];
    uint8_t *app = rom + APP_OFFSET;
    memset(rom, 0xFF, sizeof(rom));
    if (argc != 4 || !read_image(argv[1],rom,APP_OFFSET)) return 1;
    unsigned n = read_image(argv[2],app,APP_LIMIT);
    if (!image_header(app,n)) return 2;
    uint32_t crc = image_crc(app,n);
    manifest(app + APP_LIMIT,n,crc);
    FILE *out = fopen(argv[3],"wb");
    if (!out || fwrite(rom,1,sizeof(rom),out) != sizeof(rom) || fclose(out)) return 3;
    printf("AI01: application %u bytes, CRC32 %08x, combined %zu bytes\n",n,crc,sizeof(rom));
    return 0;
}
