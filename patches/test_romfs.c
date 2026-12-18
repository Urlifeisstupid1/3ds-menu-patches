// PC test for romfsFile in source/hudfile.h: reads files out of a RomFS image (with its IVFC header)
// and compares them with the same files extracted by other tools.
// gcc -I source -o test_romfs patches/test_romfs.c
// ./test_romfs <romfs image> <extracted romfs dir> hud_LZ.bin font/Hud_JP.bcfnt ...
#include "hudfile.h"

static bool readImage(void *ctx, uint64_t off, void *buf, uint32_t size)
{
    return fseek(ctx, (long)off, SEEK_SET) == 0 && fread(buf, 1, size, ctx) == size;
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    FILE *img = fopen(argv[1], "rb");
    if (!img) return 2;
    char path[512];
    for (int i = 3; i < argc; i++) {
        size_t size, want;
        uint8_t *got = romfsFile(readImage, img, argv[i], &size);
        snprintf(path, sizeof path, "%s/%s", argv[2], argv[i]);
        uint8_t *ref = readFile(path, &want);
        if (!got || !ref || size != want || memcmp(got, ref, size)) { fprintf(stderr, "wrong %s\n", argv[i]); return 1; }
        free(got);
        free(ref);
    }
    size_t size;
    if (romfsFile(readImage, img, "font/missing.bcfnt", &size) || romfsFile(readImage, img, "nodir/hud_LZ.bin", &size)) {
        fprintf(stderr, "missing file found\n");
        return 1;
    }
    puts("ok");
    return 0;
}
