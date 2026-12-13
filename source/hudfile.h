// Builds the status bar layout file: apply option patches to hud.bin, then store it as LZ11.
// Plain C with no 3DS dependencies, so it can be tested on a PC (see patches/test_hudfile.c).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Reads a whole file. Returns NULL on failure; *size gets its length.
static uint8_t *readFile(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 0 ? malloc(n ? n : 1) : NULL;
    if (buf && fread(buf, 1, n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    if (buf) *size = n;
    return buf;
}

// Applies a patch list ([u32 offset][u32 length][bytes] ...). Rejects patches outside the data.
static bool applyPatch(uint8_t *data, size_t size, const uint8_t *pat, size_t patSize)
{
    size_t i = 0;
    while (i + 8 <= patSize) {
        uint32_t off, len;
        memcpy(&off, pat + i, 4);
        memcpy(&len, pat + i + 4, 4);
        if (len > patSize - i - 8 || off > size || len > size - off) return false;
        memcpy(data + off, pat + i + 8, len);
        i += 8 + len;
    }
    return i == patSize;
}

// Writes data as LZ11 using literals only (every flag byte 0): valid for any LZ11 decoder,
// about 1/8 bigger than the input, and needs no compressor on the 3DS.
static bool writeLz11Literal(const char *path, const uint8_t *data, size_t size)
{
    if (size >= 1 << 24) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint8_t header[4] = { 0x11, size & 0xFF, (size >> 8) & 0xFF, (size >> 16) & 0xFF };
    bool ok = fwrite(header, 1, 4, f) == 4;
    for (size_t i = 0; ok && i < size; i += 8) {
        size_t n = size - i < 8 ? size - i : 8;
        ok = fputc(0, f) != EOF && fwrite(data + i, 1, n, f) == n;
    }
    if (fclose(f) != 0) ok = false;
    return ok;
}
