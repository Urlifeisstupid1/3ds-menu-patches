// Builds the status bar files from the console's own: LZ11, diffs (patches/ctrfmt.py), option patches.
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

static uint32_t crc32(const uint8_t *data, size_t size)
{
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

// Decompresses LZ11 (*_LZ.bin). Returns NULL if the data is not valid LZ11.
static uint8_t *lz11Decompress(const uint8_t *in, size_t inSize, size_t *outSize)
{
    if (inSize < 4 || in[0] != 0x11) return NULL;
    size_t size = in[1] | in[2] << 8 | in[3] << 16, i = 4, o = 0;
    if (!size) {
        if (inSize < 8) return NULL;
        size = in[4] | in[5] << 8 | in[6] << 16 | (size_t)in[7] << 24;
        i = 8;
    }
    uint8_t *out = malloc(size ? size : 1);
    if (!out) return NULL;
    while (o < size) {
        if (i >= inSize) goto bad;
        uint8_t flags = in[i++];
        for (int b = 0; b < 8 && o < size; b++) {
            if (!(flags & 0x80 >> b)) {
                if (i >= inSize) goto bad;
                out[o++] = in[i++];
                continue;
            }
            if (i + 2 > inSize) goto bad;
            size_t n, disp, t = in[i] >> 4;
            if (t == 0) {
                if (i + 3 > inSize) goto bad;
                n = ((in[i] & 0xF) << 4 | in[i + 1] >> 4) + 0x11;
                disp = ((in[i + 1] & 0xF) << 8 | in[i + 2]) + 1;
                i += 3;
            } else if (t == 1) {
                if (i + 4 > inSize) goto bad;
                n = ((in[i] & 0xF) << 12 | in[i + 1] << 4 | in[i + 2] >> 4) + 0x111;
                disp = ((in[i + 2] & 0xF) << 8 | in[i + 3]) + 1;
                i += 4;
            } else {
                n = t + 1;
                disp = ((in[i] & 0xF) << 8 | in[i + 1]) + 1;
                i += 2;
            }
            if (disp > o || n > size - o) goto bad;
            for (; n; n--, o++) out[o] = out[o - disp];
        }
    }
    *outSize = size;
    return out;
bad:
    free(out);
    return NULL;
}

// Rebuilds one of our files from the console's copy with a diff ("MTD1", made by patches/ctrfmt.py).
// Returns NULL if the source is not the file the diff was made for (another HOME Menu version), or
// the diff is broken.
static uint8_t *applyDiff(const uint8_t *src, size_t srcSize, const uint8_t *dif, size_t difSize,
                          size_t *outSize)
{
    uint32_t h[4];
    if (difSize < 20 || memcmp(dif, "MTD1", 4)) return NULL;
    memcpy(h, dif + 4, sizeof h);
    if (h[0] != srcSize || h[1] != crc32(src, srcSize)) return NULL;
    uint8_t *out = malloc(h[2] ? h[2] : 1);
    if (!out) return NULL;
    size_t i = 20, o = 0;
    while (i + 8 <= difSize) {
        uint32_t off, len;
        memcpy(&off, dif + i, 4);
        memcpy(&len, dif + i + 4, 4);
        i += 8;
        const uint8_t *from = off == 0xFFFFFFFF ? dif + i : src + off;
        if (off == 0xFFFFFFFF ? len > difSize - i : off > srcSize || len > srcSize - off) break;
        if (len > h[2] - o) break;
        memcpy(out + o, from, len);
        o += len;
        if (off == 0xFFFFFFFF) i += len;
    }
    if (i != difSize || o != h[2] || crc32(out, o) != h[3]) {
        free(out);
        return NULL;
    }
    *outSize = o;
    return out;
}

// The text of one label in an MSBT message file, as UTF-16 (status bar texts are plain, without tags).
// Returns its length, or -1 if the label is missing or the file is broken.
static int msbtText(const uint8_t *m, size_t size, const char *label, uint16_t *out, int max)
{
    const uint8_t *lbl = NULL, *txt = NULL;
    uint32_t lblSize = 0, txtSize = 0;
    if (size < 0x20 || memcmp(m, "MsgStdBn", 8)) return -1;
    for (size_t pos = 0x20; pos + 16 <= size;) {
        uint32_t n;
        memcpy(&n, m + pos + 4, 4);
        if (n > size - pos - 16) return -1;
        if (!memcmp(m + pos, "LBL1", 4)) { lbl = m + pos + 16; lblSize = n; }
        if (!memcmp(m + pos, "TXT2", 4)) { txt = m + pos + 16; txtSize = n; }
        pos = (pos + 16 + n + 15) & ~(size_t)15;
    }
    if (!lbl || !txt || lblSize < 4 || txtSize < 4) return -1;
    uint32_t buckets, count, index = UINT32_MAX;
    memcpy(&buckets, lbl, 4);
    size_t len = strlen(label);
    for (uint32_t b = 0; b < buckets && 12 + 8 * (size_t)b <= lblSize && index == UINT32_MAX; b++) {
        uint32_t n, off;
        memcpy(&n, lbl + 4 + 8 * b, 4);
        memcpy(&off, lbl + 8 + 8 * b, 4);
        for (uint32_t k = 0; k < n && off < lblSize; k++) {
            uint8_t l = lbl[off];
            if (off + 1 + l + 4 > lblSize) return -1;
            if (l == len && !memcmp(lbl + off + 1, label, len)) { memcpy(&index, lbl + off + 1 + l, 4); break; }
            off += 1 + l + 4;
        }
    }
    memcpy(&count, txt, 4);
    if (index >= count || 8 + 4 * (size_t)index > txtSize) return -1;
    uint32_t start, end = txtSize;
    memcpy(&start, txt + 4 + 4 * index, 4);
    if (index + 1 < count) memcpy(&end, txt + 8 + 4 * index, 4);
    if (start > end || end > txtSize) return -1;
    int n = 0;
    for (uint32_t i = start; i + 1 < end && n < max - 1; i += 2) {
        uint16_t c = txt[i] | txt[i + 1] << 8;
        if (!c) break;
        out[n++] = c;
    }
    out[n] = 0;
    return n;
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
// Reads size bytes at off from a RomFS image; false on failure.
typedef bool (*ReadAt)(void *ctx, uint64_t off, void *buf, uint32_t size);

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// Whether a RomFS entry's UTF-16 name (at name, len bytes, inside a table of end bytes) is the ASCII name n.
static bool romfsName(const uint8_t *table, uint32_t name, uint32_t len, uint32_t end, const char *n, size_t nl)
{
    if (len != nl * 2 || name > end || len > end - name) return false;
    for (size_t i = 0; i < nl; i++)
        if (table[name + 2 * i] != (uint8_t)n[i] || table[name + 2 * i + 1]) return false;
    return true;
}

// One file of a RomFS image ("font/Hud_JP.bcfnt"), whole and malloc'd; NULL if missing or damaged.
// The image may start with its IVFC header: level 3 then follows the master hash, aligned to its block size.
static uint8_t *romfsFile(ReadAt read, void *ctx, const char *path, size_t *size)
{
    uint8_t h[0x60];
    uint64_t l3 = 0;
    if (!read(ctx, 0, h, sizeof h)) return NULL;
    if (!memcmp(h, "IVFC", 4)) {
        if (le32(h + 0x4C) > 16) return NULL;
        uint64_t block = 1u << le32(h + 0x4C);
        l3 = (0x60 + le32(h + 0x08) + block - 1) / block * block;
        if (!read(ctx, l3, h, 0x28)) return NULL;
    }
    // level 3 header: directory entries at 0x0C (size 0x10), file entries at 0x1C (0x20), file data at 0x24
    uint32_t dOff = le32(h + 0x0C), dSize = le32(h + 0x10), fOff = le32(h + 0x1C), fSize = le32(h + 0x20);
    uint64_t data = l3 + le32(h + 0x24);
    if (le32(h) != 0x28 || dSize < 0x18 || fSize < 0x20 || dSize > 0x100000 || fSize > 0x100000) return NULL;
    uint8_t *dirs = malloc(dSize + 1), *files = malloc(fSize + 1), *out = NULL;
    if (!dirs || !files || !read(ctx, l3 + dOff, dirs, dSize) || !read(ctx, l3 + fOff, files, fSize)) goto done;

    // Directory entry: sibling 0x04, first child 0x08, first file 0x0C, name length 0x14, name 0x18.
    // File entry: sibling 0x04, data offset 0x08 (u64), size 0x10 (u64), name length 0x1C, name 0x20.
    uint32_t dir = 0, steps = 0;
    for (;;) {
        const char *slash = strchr(path, '/');
        size_t nl = slash ? (size_t)(slash - path) : strlen(path);
        bool last = !slash;
        uint32_t e = le32(dirs + dir + (last ? 0x0C : 0x08));
        for (; e != 0xFFFFFFFF; e = le32((last ? files : dirs) + e + 0x04)) {
            if (++steps > 100000 || e > (last ? fSize : dSize) - (last ? 0x20 : 0x18)) goto done;  // loops, bad offsets
            const uint8_t *t = last ? files : dirs;
            if (romfsName(t, e + (last ? 0x20 : 0x18), le32(t + e + (last ? 0x1C : 0x14)), last ? fSize : dSize, path, nl)) break;
        }
        if (e == 0xFFFFFFFF) goto done;
        if (last) {
            uint64_t off = le32(files + e + 0x08) | (uint64_t)le32(files + e + 0x0C) << 32;
            uint64_t n = le32(files + e + 0x10) | (uint64_t)le32(files + e + 0x14) << 32;
            if (n > 0x1000000 || !(out = malloc(n ? n : 1))) goto done;
            if (!read(ctx, data + off, out, (uint32_t)n)) { free(out); out = NULL; goto done; }
            *size = n;
            goto done;
        }
        dir = e;
        path = slash + 1;
    }
done:
    free(dirs);
    free(files);
    return out;
}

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
