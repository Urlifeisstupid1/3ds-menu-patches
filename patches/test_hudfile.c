// PC test for source/hudfile.h: builds hud_LZ.bin from the console's original, like the app does.
// gcc -I source -o test_hudfile patches/test_hudfile.c
// ./test_hudfile out.bin <dump>/romfs/hud_LZ.bin romfs/hud.dif romfs/hud/a.pat ...
#include "hudfile.h"

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    size_t lzSize, origSize, difSize, size, ps;
    uint8_t *lz = readFile(argv[2], &lzSize), *dif = readFile(argv[3], &difSize);
    uint8_t *orig = lz ? lz11Decompress(lz, lzSize, &origSize) : NULL;
    uint8_t *hud = orig && dif ? applyDiff(orig, origSize, dif, difSize, &size) : NULL;
    if (!hud) { fprintf(stderr, "could not rebuild the layout\n"); return 1; }
    // a diff for another file, a damaged diff and damaged LZ11 must be refused
    orig[0] ^= 1;
    if (applyDiff(orig, origSize, dif, difSize, &ps)) { fprintf(stderr, "wrong source accepted\n"); return 1; }
    orig[0] ^= 1;
    dif[difSize - 1] ^= 1;
    if (applyDiff(orig, origSize, dif, difSize, &ps)) { fprintf(stderr, "damaged diff accepted\n"); return 1; }
    if (lz11Decompress(lz, lzSize / 2, &ps)) { fprintf(stderr, "cut LZ11 accepted\n"); return 1; }
    for (int i = 4; i < argc; i++) {
        uint8_t *pat = readFile(argv[i], &ps);
        if (!pat || !applyPatch(hud, size, pat, ps)) { fprintf(stderr, "bad patch %s\n", argv[i]); return 1; }
        free(pat);
    }
    // a patch reaching past the end must be refused
    uint8_t bad[12] = { 0 };
    uint32_t off = (uint32_t)size - 2, len = 4;
    memcpy(bad, &off, 4); memcpy(bad + 4, &len, 4);
    if (applyPatch(hud, size, bad, sizeof bad)) { fprintf(stderr, "out-of-range patch accepted\n"); return 1; }
    return writeLz11Literal(argv[1], hud, size) ? 0 : 1;
}
