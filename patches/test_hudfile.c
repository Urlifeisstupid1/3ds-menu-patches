// PC test for source/hudfile.h: builds hud_LZ.bin for the given patches, like the app does.
// gcc -I source -o test_hudfile patches/test_hudfile.c && ./test_hudfile out.bin romfs/hud.bin romfs/hud/a.pat ...
#include "hudfile.h"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    size_t size, ps;
    uint8_t *hud = readFile(argv[2], &size);
    if (!hud) return 1;
    for (int i = 3; i < argc; i++) {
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
