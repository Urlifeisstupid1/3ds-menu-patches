// Menu Tweaks: pick HOME Menu tweaks, then build and install the matching Luma patch files.
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include "statusbar.h"
#include <dirent.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "hudfile.h"
#include "update.h"

#define CFG_PATH  "sdmc:/3ds/menu-tweaks.cfg"

// What differs between the regions' HOME Menus. `menu` is set once at start, from the console's region.
typedef struct {
    u32 title;           // title id low word
    const char *msbt;    // prefix of its message_hud language folders
    const char *suffix;  // of romfs:/code and exheader.bin (patches/gen_patches.py)
    int version;         // title version of HOME Menu 11.17, which the code patches are for
} Menu;
static const Menu menuEUR = { 0x00009802, "EU_", "", 29 }, menuUSA = { 0x00008F02, "US_", "_us", 30 };
static const Menu *menu = &menuEUR;

// A path in Luma's folder for this HOME Menu; good until the next call.
static const char *titlePath(const char *sub)
{
    static char path[128];
    snprintf(path, sizeof path, "sdmc:/luma/titles/00040030%08lX%s", (unsigned long)menu->title, sub);
    return path;
}

// Listed left to right as they appear on the status bar.
enum { OPT_WALKCOIN, OPT_SPEED, OPT_DATE, OPT_CLOCK, OPT_ZERO, OPT_COLON, OPT_PERCENT, OPT_ICON, OPT_LOWBAT, NUM_OPTIONS };

// How many settings each option has. Their names, in each language, are in lang.h.
static const int counts[NUM_OPTIONS] = { [OPT_WALKCOIN] = 4, [OPT_SPEED] = 3, [OPT_DATE] = 4, [OPT_CLOCK] = 3,
                                         [OPT_ZERO] = 3, [OPT_COLON] = 2, [OPT_PERCENT] = 2, [OPT_ICON] = 2,
                                         [OPT_LOWBAT] = 2 };

static int values[NUM_OPTIONS];
static int saved[NUM_OPTIONS];  // as last saved: rows that differ are marked

#include "lang.h"
static const Lang *L = &english;  // by the system language, set at start

// A fingerprint of the patch files this build installs; the one last installed is kept in the settings
// file, so an update that changes them can ask to reapply.
static u32 patchHash, installedHash;

static void loadConfig(void)
{
    FILE *f = fopen(CFG_PATH, "r");
    if (!f) return;
    char line[128] = "";
    if (fgets(line, sizeof line, f)) {
        // v3 saves in this order (before "Low battery" existed, with one value fewer); v2 used the order
        // below (and before "Clock colon" existed, had one value fewer still).
        static const int v2[8] = { OPT_PERCENT, OPT_ICON, OPT_CLOCK, OPT_ZERO, OPT_DATE, OPT_WALKCOIN, OPT_SPEED, OPT_COLON };
        int v[NUM_OPTIONS] = { 0 }, mask, old = 0;
        int n = sscanf(line, "v3 %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]);
        if (n < 8) {
            old = 1;
            n = sscanf(line, "v2 %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
        }
        if (n >= (old ? 7 : 8)) {
            for (int i = 0; i < (old ? 8 : NUM_OPTIONS); i++) {
                int o = old ? v2[i] : i;
                values[o] = v[i] >= 0 && v[i] < counts[o] ? v[i] : 0;
            }
        } else if (sscanf(line, "%d", &mask) == 1) {  // v0.1: bit 1 = battery %, 2 = icon, 4 = 12-hour
            values[OPT_PERCENT] = mask & 1; values[OPT_ICON] = !!(mask & 2); values[OPT_CLOCK] = !!(mask & 4);
        }
    }
    unsigned long hash;
    if (fgets(line, sizeof line, f) && sscanf(line, "patches %lx", &hash) == 1) installedHash = hash;
    fclose(f);
}

static bool saveConfig(u32 hash)
{
    mkdir("sdmc:/3ds", 0777);
    FILE *f = fopen(CFG_PATH, "w");
    if (!f) return false;
    fprintf(f, "v3");
    for (int i = 0; i < NUM_OPTIONS; i++) fprintf(f, " %d", values[i]);
    fprintf(f, "\npatches %08lx\n", (unsigned long)hash);
    return fclose(f) == 0;
}

static bool writeFile(const char *path, const uint8_t *data, size_t size)
{
    FILE *out = fopen(path, "wb");
    bool ok = out && fwrite(data, 1, size, out) == size;
    if (out && fclose(out) != 0) ok = false;
    return ok;
}

static bool copyFile(const char *src, const char *dst)
{
    size_t size;
    uint8_t *data = readFile(src, &size);
    bool ok = data && writeFile(dst, data, size);
    free(data);
    return ok;
}

// The HOME Menu's RomFS. fs:USER refuses another title's RomFS whatever the permissions (0xD9004676),
// so it is read through PxiFS0, the FS <-> Process9 interface, which Process9 decrypts and Luma3DS hands
// out with svcControlService, as Checkpoint and 3dssavesync do.
static Handle pxi;
static FSPXI_Archive homeArchive;
static FSPXI_File homeRomfs;

static Result __attribute__((naked)) svcControlService(u32 op, Handle *out, const char *name)
{
    __asm__ volatile("svc 0xB0\n\tbx lr");
}

static Result openHome(void)
{
    s64 luma;
    if (R_FAILED(svcGetSystemInfo(&luma, 0x10000, 0))) return 0xFFFFFFFF;  // not Luma3DS: no svcControlService
    u32 arch[4] = { menu->title, 0x00040030, MEDIATYPE_NAND, 0 };
    // Title access: content 0, NCCH section 0 (RomFS), a mask allowing every content type, no seed.
    u32 file[9] = { 0, 0, 0, 0x3F };
    Result rc = svcControlService(0 /* steal client session */, &pxi, "PxiFS0");
    if (R_SUCCEEDED(rc))
        rc = FSPXI_OpenArchive(pxi, &homeArchive, ARCHIVE_SAVEDATA_AND_CONTENT, (FS_Path){ PATH_BINARY, sizeof arch, arch });
    if (R_SUCCEEDED(rc))
        rc = FSPXI_OpenFile(pxi, &homeRomfs, homeArchive, (FS_Path){ PATH_BINARY, sizeof file, file }, FS_OPEN_READ, 0);
    return rc;
}

static void closeHome(void)
{
    if (homeRomfs) FSPXI_CloseFile(pxi, homeRomfs);
    if (homeArchive) FSPXI_CloseArchive(pxi, homeArchive);
    if (pxi) svcCloseHandle(pxi);
}

// PXI reads go through page-aligned buffers in whole 0x1000-byte blocks.
static bool homeRead(void *ctx, uint64_t off, void *buf, uint32_t size)
{
    enum { CHUNK = 0x10000 };
    u8 *b = homeRomfs ? memalign(0x1000, CHUNK) : NULL;
    bool ok = b != NULL;
    while (ok && size) {
        u64 start = off & ~0xFFFULL;
        u32 skip = off - start, n = size < CHUNK - skip ? size : CHUNK - skip, got = 0;
        ok = R_SUCCEEDED(FSPXI_ReadFile(pxi, homeRomfs, &got, start, b, (skip + n + 0xFFF) & ~0xFFF)) && got >= skip + n;
        if (ok) memcpy(buf, b + skip, n);
        buf = (u8 *)buf + n, off += n, size -= n;
    }
    free(b);
    return ok;
}

// One of our files, made from the console's own copy (a path in the HOME Menu's RomFS) and our diff.
// NULL if the file is missing or is not the one the diff was made for.
static uint8_t *buildFile(const char *home, bool lz, const char *dif, size_t *size)
{
    size_t rawSize, srcSize = 0, difSize;
    uint8_t *raw = romfsFile(homeRead, NULL, home, &rawSize), *d = readFile(dif, &difSize);
    uint8_t *src = raw && lz ? lz11Decompress(raw, rawSize, &srcSize) : raw;
    if (src == raw) srcSize = rawSize;
    uint8_t *out = src && d ? applyDiff(src, srcSize, d, difSize, size) : NULL;
    if (src != raw) free(src);
    free(raw);
    free(d);
    return out;
}

// Built at start from the console's files: the status bar layout (before option patches) and font.
static uint8_t *hudBase, *fontData;
static size_t hudSize, fontSize;

// FNV-1a over the names and bytes of every file under dir (the RomFS lists them in a fixed order).
static u32 hashFiles(const char *dir, u32 h)
{
    DIR *d = opendir(dir);
    if (!d) return h;
    struct dirent *e;
    char path[320];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "cacert.pem")) continue;  // not a patch
        snprintf(path, sizeof path, "%s%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/", e->d_name);
        for (const char *c = e->d_name; *c; c++) h = (h ^ (u8)*c) * 16777619u;
        size_t size;
        uint8_t *data = e->d_type == DT_DIR ? NULL : readFile(path, &size);
        if (e->d_type == DT_DIR) h = hashFiles(path, h);
        for (size_t i = 0; data && i < size; i++) h = (h ^ data[i]) * 16777619u;
        free(data);
    }
    closedir(d);
    return h;
}

// Appends a file's bytes to an open file.
static bool appendFile(FILE *out, const char *src)
{
    size_t size;
    uint8_t *data = readFile(src, &size);
    if (!data) return false;
    bool ok = fwrite(data, 1, size, out) == size;
    free(data);
    return ok;
}

static bool installCode(void)
{
    const char *parts[6];  // one for each line below
    int n = 0;
    if (values[OPT_PERCENT]) parts[n++] = "percent";
    if (values[OPT_ICON])    parts[n++] = "icon";
    if (values[OPT_LOWBAT])  parts[n++] = "lowbat";
    if (values[OPT_ICON] || values[OPT_LOWBAT]) parts[n++] = "charger";
    if (values[OPT_CLOCK])   parts[n++] = "hour12";
    if (values[OPT_COLON])   parts[n++] = "colon";
    if (!n) return true;

    FILE *f = fopen(titlePath("/code.ips"), "wb");
    if (!f) return false;
    bool ok = fwrite("PATCH", 1, 5, f) == 5;
    char src[64];
    for (int i = 0; i < n; i++) {
        snprintf(src, sizeof src, "romfs:/code%s/%s.ips", menu->suffix, parts[i]);
        ok = ok && appendFile(f, src);
    }
    ok = ok && fwrite("EOF", 1, 3, f) == 3;
    if (fclose(f) != 0) ok = false;
    snprintf(src, sizeof src, "romfs:/exheader%s.bin", menu->suffix);
    return ok && copyFile(src, titlePath("/exheader.bin"));
}

static bool installHud(void)
{
    size_t size = hudSize, patSize;
    uint8_t *hud = malloc(size);
    if (!hud) return false;
    memcpy(hud, hudBase, size);
    char path[64];
    bool ok = true;
    const char *names[3] = { "walkcoin", "speed", "ampm" };
    const int choice[3] = { values[OPT_WALKCOIN], values[OPT_SPEED], values[OPT_CLOCK] == 2 };
    for (int i = 0; i < 3 && ok; i++) {
        snprintf(path, sizeof path, "romfs:/hud/%s%d.pat", names[i], choice[i]);
        uint8_t *pat = readFile(path, &patSize);
        ok = pat && applyPatch(hud, size, pat, patSize);
        free(pat);
    }
    ok = ok && writeLz11Literal(titlePath("/romfs/hud_LZ.bin"), hud, size);
    free(hud);
    return ok;
}

// Writes or removes the status bar texts for every language the app has files for in this region.
static bool installMessages(bool install)
{
    DIR *d = opendir("romfs:/msbt");
    if (!d) return false;
    bool ok = true;
    struct dirent *e;
    char src[320], dst[320], home[320];
    if (install) mkdir(titlePath("/romfs/message_hud"), 0777);
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, menu->msbt, strlen(menu->msbt))) continue;  // the other region's
        snprintf(dst, sizeof dst, "%s/%.32s", titlePath("/romfs/message_hud"), e->d_name);
        if (!install) {
            snprintf(dst + strlen(dst), sizeof dst - strlen(dst), "/hud_msbt_LZ.bin");
            remove(dst);
            continue;
        }
        mkdir(dst, 0777);
        snprintf(dst + strlen(dst), sizeof dst - strlen(dst), "/hud_msbt_LZ.bin");
        snprintf(src, sizeof src, "romfs:/msbt/%s/d%dz%da%d.dif", e->d_name, values[OPT_DATE], values[OPT_ZERO],
                 values[OPT_CLOCK] == 2);
        snprintf(home, sizeof home, "message_hud/%s/hud_msbt_LZ.bin", e->d_name);
        size_t size;
        uint8_t *msbt = buildFile(home, true, src, &size);
        ok &= msbt && writeLz11Literal(dst, msbt, size);
        free(msbt);
    }
    closedir(d);
    return ok;
}

// Written next to our patches, so files without it came from another HOME Menu mod.
#define MARKER "/menu-tweaks.txt"

// Patch files in the HOME Menu's folder that Menu Tweaks didn't write: saving would replace them.
// Before 0.4 there was no marker, so an existing settings file means the files are ours.
static bool otherMods(void)
{
    struct stat st;
    static const char *files[] = { "/code.ips", "/exheader.bin", "/romfs/hud_LZ.bin", "/romfs/font/Hud_JP.bcfnt" };
    if (stat(titlePath(MARKER), &st) == 0 || stat(CFG_PATH, &st) == 0) return false;
    for (int i = 0; i < 4; i++) if (stat(titlePath(files[i]), &st) == 0) return true;
    return false;
}

// Only our own files are removed; anything else in the folder is left alone.
static void removePatches(void)
{
    remove(titlePath("/code.ips"));
    remove(titlePath("/exheader.bin"));
    remove(titlePath("/romfs/hud_LZ.bin"));
    remove(titlePath("/romfs/font/Hud_JP.bcfnt"));
    remove(titlePath(MARKER));
    installMessages(false);
}

static bool install(void)
{
    mkdir("sdmc:/luma", 0777);
    mkdir("sdmc:/luma/titles", 0777);
    mkdir(titlePath(""), 0777);
    removePatches();
    bool ok = installCode();
    bool romfs = values[OPT_PERCENT] || values[OPT_CLOCK] == 2 || values[OPT_ZERO] || values[OPT_DATE] || values[OPT_WALKCOIN] || values[OPT_SPEED];
    if (romfs) {
        mkdir(titlePath("/romfs"), 0777);
        mkdir(titlePath("/romfs/font"), 0777);
        ok &= writeFile(titlePath("/romfs/font/Hud_JP.bcfnt"), fontData, fontSize);
        ok &= installHud();
        ok &= installMessages(true);
    }
    // Half a patch can crash the HOME Menu at boot (a cut-off code.ips jumps into code that isn't there).
    if (!ok) removePatches();
    else writeFile(titlePath(MARKER), (const uint8_t *)"Written by Menu Tweaks\n", 23);
    return saveConfig(ok ? patchHash : 0) && ok;  // hash 0: ask to reapply next start
}


// --- Drawing ---------------------------------------------------------------------------------------
// The look follows the console's system software (as 3dsDL does): khaki screens, cream buttons, a
// green focus ring and grey tabs. Sizes are in screen pixels.

#define RGBA(v, a) C2D_Color32(((v) >> 16) & 0xff, ((v) >> 8) & 0xff, (v) & 0xff, a)
#define RGB(v)     RGBA(v, 0xff)
// Text colours, darkened where small text sat under about 4.5:1 on the cream screens.
#define C_INK    RGB(0x615A4B)  // option names, panel facts
#define C_MUTED  RGB(0x6E6650)  // help, region line, values that are off, neutral status
#define C_ACCENT RGB(0x1C93C2)  // title, values that are on, update news
#define C_OK     RGB(0x2E7D46)
#define C_WARN   RGB(0xA65A0C)
#define C_ERR    RGB(0xC42A18)
#define C_TAG    RGB(0x3F7F98)  // the Option/Setting tags behind white text
#define TEXT_BOOST 1.4f  // the scales below are for the system font at this boost
#define T_TITLE 0.78f
#define T_TAB   0.6f
#define T_SMALL 0.54f
#define T_ROW   0.52f
#define T_TAG   0.4f

enum { TOP_LEFT = 1, TOP_RIGHT = 2, BOTTOM_LEFT = 4, BOTTOM_RIGHT = 8, ALL = 15 };
typedef struct { float at; u32 color; } Stop;

static C2D_TextBuf textBuf;
static float fontLine = 30;  // the system font's line feed at scale 1, set at start

static u32 mix(u32 a, u32 b, float t)
{
    u32 out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        float ca = (a >> shift) & 0xff, cb = (b >> shift) & 0xff;
        out |= (u32)(ca + (cb - ca) * t + 0.5f) << shift;
    }
    return out;
}

static u32 alpha(u32 c, float a) { return (c & 0x00ffffff) | (u32)(((c >> 24) & 0xff) * a) << 24; }

static u32 colorAt(const Stop *stops, int n, float t)
{
    if (t <= stops[0].at) return stops[0].color;
    for (int i = 1; i < n; i++)
        if (t <= stops[i].at) return mix(stops[i - 1].color, stops[i].color, (t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return stops[n - 1].color;
}

// How far a rounded corner cuts into row y (0..h) of a shape h tall with radius r.
static float cut(float y, float h, float r, bool top, bool bottom)
{
    float d = top && y < r ? r - y : bottom && y > h - r ? y - (h - r) : 0;
    return d > 0 ? r - sqrtf(r * r - d * d) : 0;
}

// One row of a shape, its two ends drawn partly see-through for smooth edges.
static void span(float x0, float x1, float y, float h, u32 c)
{
    float l = ceilf(x0), r = floorf(x1);
    if (r > l) C2D_DrawRectSolid(l, y, 0, r - l, h, c);
    if (l - x0 > 0.01f) C2D_DrawRectSolid(l - 1, y, 0, 1, h, alpha(c, l - x0));
    if (x1 - r > 0.01f) C2D_DrawRectSolid(r, y, 0, 1, h, alpha(c, x1 - r));
}

// A rounded rectangle filled with a vertical gradient, drawn a pixel row at a time.
static void fillShape(float x, float y, float w, float h, float r, int corners, const Stop *stops, int n)
{
    r = fminf(r, fminf(w, h) / 2);
    for (float row = 0; row < h; row += 1) {
        float rh = fminf(1, h - row), mid = row + rh / 2;
        float l = cut(mid, h, r, corners & TOP_LEFT, corners & BOTTOM_LEFT);
        float rr = cut(mid, h, r, corners & TOP_RIGHT, corners & BOTTOM_RIGHT);
        span(x + l, x + w - rr, y + row, rh, colorAt(stops, n, mid / h));
    }
}

static void fillRound(float x, float y, float w, float h, float r, int corners, u32 c)
{
    Stop s[] = { { 0, c }, { 1, c } };
    fillShape(x, y, w, h, r, corners, s, 2);
}

// A rounded outline `width` thick.
static void strokeRound(float x, float y, float w, float h, float r, float width, u32 c)
{
    r = fminf(r, fminf(w, h) / 2);
    float ir = fmaxf(0, r - width);
    for (float row = 0; row < h; row += 1) {
        float rh = fminf(1, h - row), mid = row + rh / 2;
        float o = cut(mid, h, r, true, true);
        if (mid < width || mid > h - width) {
            span(x + o, x + w - o, y + row, rh, c);
        } else {
            float i = width + cut(mid - width, h - 2 * width, ir, true, true);
            span(x + o, x + i, y + row, rh, c);
            span(x + w - i, x + w - o, y + row, rh, c);
        }
    }
}

static float lineHeight(float scale) { return ceilf(scale * TEXT_BOOST * fontLine); }

static float textWidth(const char *str, float scale)
{
    C2D_Text t;
    float w;
    C2D_TextParse(&t, textBuf, str);
    C2D_TextGetDimensions(&t, scale * TEXT_BOOST, scale * TEXT_BOOST, &w, NULL);
    return w;
}

// The scale at which str fits in maxW: the 3DS font is wider than it looks, so measure.
static float fit(const char *str, float scale, float maxW)
{
    float w = textWidth(str, scale);
    return w > maxW ? scale * maxW / w : scale;
}

// The scale at which str, word-wrapped to maxW, fits in maxH. Measured in its own buffer, cleared for each
// try, so the frame's text buffer doesn't fill up. Wraps at spaces, as C2D_WordWrap does.
static C2D_TextBuf measureBuf;
static float fitWrapped(const char *str, float scale, float maxW, float maxH)
{
    for (int tries = 0; tries < 8; tries++) {
        if (tries) scale *= 0.93f;  // shrink only before a measurement, so the result is always measured
        char line[256] = "", next[256];
        int lines = 1;
        for (const char *w = str; *w;) {
            const char *end = strchr(w, ' ');
            int len = end ? end - w : (int)strlen(w);
            snprintf(next, sizeof next, "%s%s%.*s", line, *line ? " " : "", len, w);
            C2D_Text t;
            float width;
            C2D_TextBufClear(measureBuf);
            C2D_TextParse(&t, measureBuf, next);
            C2D_TextGetDimensions(&t, scale * TEXT_BOOST, scale * TEXT_BOOST, &width, NULL);
            if (width > maxW && *line) { lines++; snprintf(line, sizeof line, "%.*s", len, w); }
            else snprintf(line, sizeof line, "%s", next);
            w += len;
            while (*w == ' ') w++;
        }
        if (lines * lineHeight(scale) <= maxH) break;
    }
    return scale;
}

// flags: 0 (x is the left), C2D_AlignCenter (the centre) or C2D_AlignRight (the right).
static void text(const char *str, float x, float y, float scale, u32 color, u32 flags)
{
    C2D_Text t;
    C2D_TextParse(&t, textBuf, str);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, flags | C2D_WithColor, x, y, 0, scale * TEXT_BOOST, scale * TEXT_BOOST, color);
}

// Text centred on a line of height h at y.
static void textMid(const char *str, float x, float y, float h, float scale, u32 color, u32 flags)
{
    text(str, x, y + (h - lineHeight(scale)) / 2 + 1, scale, color, flags);
}

static float pulse(void) { return 0.5f + 0.5f * sinf(osGetTime() * (2 * M_PI / 1200)); }

static void drawFocus(float x, float y, float w, float h, float r)
{
    const float gap = 2.5f, width = 2.5f, glow = 0.55f + 0.45f * pulse();
    x -= gap; y -= gap; w += 2 * gap; h += 2 * gap; r += gap;
    strokeRound(x - 1, y - 1, w + 2, h + 2, r + 1, 1.5f, alpha(RGB(0xA0FAA0), glow * 0.8f));
    strokeRound(x, y, w, h, r, width, RGB(0x3CDC78));
    strokeRound(x + width, y + width, w - 2 * width, h - 2 * width, r - width, 1, alpha(RGB(0xA0FAA0), glow * 0.6f));
}

// A grey tab at the bottom of the bottom screen, with its key ("START" or a button glyph).
static void drawTab(float x, float w, int corners, const char *label, const char *key, bool glyph, bool blue)
{
    const float y = 209, h = 31;
    fillRound(x - (corners & TOP_RIGHT ? 0 : 2), y - 2, w + 2, h + 2, 24, corners, RGBA(0x000000, 0x30));
    fillRound(x, y, w, h, 15.5f, corners, RGB(0xC4C4C4));
    Stop body[] = { { 0, RGB(0x8A8A8A) }, { 0.12f, RGB(0x7C7C7C) }, { 0.6f, RGB(0x707070) }, { 1, RGB(0x666666) } };
    Stop blueBody[] = { { 0, RGB(0x3C8FB4) }, { 0.12f, RGB(0x2F82A8) }, { 0.6f, RGB(0x1E6E92) }, { 1, RGB(0x145F80) } };
    fillShape(x, y + 2, w, h - 2, 21, corners, blue ? blueBody : body, 4);
    float keyW = glyph ? textWidth(key, 0.56f) + 4 : textWidth(key, 0.36f) + 11 + 5;
    float labelScale = fit(label, T_TAB, w - 6 - keyW - 14), labelW = textWidth(label, labelScale);
    float centre = corners & TOP_LEFT ? x + 6 + (w - 6) / 2 : x + (w - 6) / 2;
    float kx = roundf(centre - (labelW + keyW) / 2), ly = y + 3.5f, lh = h - 3;
    if (glyph) {
        textMid(key, kx, ly, lh, 0.56f, RGB(0xFFFFFF), 0);
    } else {
        fillRound(kx, ly + (lh - 15) / 2, keyW - 5, 15, 4, ALL, RGB(0xFFFFFF));
        textMid(key, kx + (keyW - 5) / 2, ly + (lh - 15) / 2 - 0.5f, 15, 0.36f, RGB(0x6C6C6C), C2D_AlignCenter);
    }
    textMid(label, kx + keyW, ly, lh, labelScale, RGB(0xFFFFFF), 0);
}

// Only draw inside this box of the bottom screen (it is turned sideways in memory).
static void clip(float x, float y, float w, float h)
{
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - (y + h), 320 - (x + w), 240 - y, 320 - x);
}

static void unclip(void)
{
    C2D_Flush();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}

// --- The status bar preview, made from the HOME Menu's own font and icons --------------------------

// The layout's 16 px text from this font is drawn at full size, pixel for pixel, as the HOME Menu does.

// The preview's pictures, made at start from the console's files, in one texture.
static StatusSprites sprites;
static C3D_Tex hudTex;
static Tex3DS_SubTexture hudSub[SB_ICONS + SB_GLYPHS];
static bool hudReady;

static Pic *hudPic(int i) { return i < SB_ICONS ? &sprites.icon[i] : &sprites.glyph[i - SB_ICONS].pic; }

static bool hudAtlas(void)
{
    enum { W = 512, H = 256 };
    if (!C3D_TexInit(&hudTex, W, H, GPU_RGBA8)) return false;
    u32 *tex = hudTex.data;
    memset(tex, 0, hudTex.size);
    int x = 0, y = 0, rowH = 0;
    for (int i = 0; i < SB_ICONS + sprites.glyphs; i++) {
        Pic *p = hudPic(i);
        if (!p->px) continue;
        if (x + p->w > W) { x = 0; y += rowH + 1; rowH = 0; }
        if (y + p->h > H) return false;
        for (int py = 0; py < p->h; py++)
            for (int px = 0; px < p->w; px++) {
                // 8x8 tiles in Morton order, top row first, as the system font's sheets (texel() reads them so).
                int tx = x + px, ty = y + py, m = 0;
                for (int b = 0; b < 3; b++) m |= ((tx >> b) & 1) << (2 * b) | ((ty >> b) & 1) << (2 * b + 1);
                tex[((ty / 8) * (W / 8) + tx / 8) * 64 + m] = PX(*p, px, py);
            }
        hudSub[i] = (Tex3DS_SubTexture){ p->w, p->h, (float)x / W, 1 - (float)y / H, (float)(x + p->w) / W,
                                         1 - (float)(y + p->h) / H };
        x += p->w + 1;
        if (p->h > rowH) rowH = p->h;
    }
    C3D_TexFlush(&hudTex);
    C3D_TexSetFilter(&hudTex, GPU_NEAREST, GPU_NEAREST);  // sharp pixels
    return true;
}

static void hudImage(int i, int x, int y)
{
    if (hudPic(i)->px) C2D_DrawImageAt((C2D_Image){ &hudTex, &hudSub[i] }, x, y, 0, NULL, 1, 1);
}

// Columns sx..sx+sw of picture i, stretched sideways by scaleX.
static void hudPart(int i, int sx, int sw, int x, int y, float scaleX)
{
    if (!hudPic(i)->px) return;
    Tex3DS_SubTexture t = hudSub[i];
    t.width = sw;
    t.left += (float)sx / hudTex.width;
    t.right = t.left + (float)sw / hudTex.width;
    C2D_DrawImageAt((C2D_Image){ &hudTex, &t }, x, y, 0, NULL, scaleX, 1);
}

// The mode pill at (24, 1), as wide as its text: 95 px for "Internet" on a real console.
// shortcut: the pill stops growing at 95 px so it stays clear of the steps icon at 120; wider texts
// use the padding, and only text wider than the space between the ends shrinks (all modes alike). Check against a real
// console showing StreetPass.
// The HOME Menu's own status bar texts in the console's language (English until read).
static char netLabels[NET_MODES][48] = { "Internet", "StreetPass", "Local", "Enabled", "Disabled" };
static char weekNames[7][24] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static char dateFormat[32] = "%d/%M (%w)";
static char hourFormat[16] = "%I";

static void utf16ToUtf8(char *out, size_t n, const uint16_t *in)
{
    ssize_t k = utf16_to_utf8((uint8_t *)out, in, n - 1);  // counts on past n - 1 when it cuts the text
    out[k < 0 ? 0 : (size_t)k < n ? k : n - 1] = 0;
}

static void readHomeTexts(void)
{
    static const char *weeks[7] = { "week_sun", "week_mon", "week_tue", "week_wed", "week_thu", "week_fri", "week_sat" };
    char path[64], label[16];
    // The US HOME Menu has no German, Italian, Dutch or Russian: those read its English texts.
    struct stat st;
    snprintf(path, sizeof path, "romfs:/msbt/%s%s", menu->msbt, L->msbt);
    const char *language = stat(path, &st) == 0 ? L->msbt : "English";
    snprintf(path, sizeof path, "message_hud/%s%s/hud_msbt_LZ.bin", menu->msbt, language);
    size_t rawSize, size = 0;
    uint8_t *raw = romfsFile(homeRead, NULL, path, &rawSize), *m = raw ? lz11Decompress(raw, rawSize, &size) : NULL;
    uint16_t u[48];
    for (int i = 0; m && i < NET_MODES; i++) {
        snprintf(label, sizeof label, "lau_connect%d", i);
        if (msbtText(m, size, label, u, 48) > 0) utf16ToUtf8(netLabels[i], sizeof netLabels[i], u);
    }
    for (int i = 0; m && i < 7; i++)
        if (msbtText(m, size, weeks[i], u, 48) > 0) utf16ToUtf8(weekNames[i], sizeof weekNames[i], u);
    if (m && msbtText(m, size, "lau_date", u, 48) > 0) utf16ToUtf8(dateFormat, sizeof dateFormat, u);
    if (m && msbtText(m, size, "lau_hours", u, 48) > 0) utf16ToUtf8(hourFormat, sizeof hourFormat, u);
    free(m);
    free(raw);
}

static void drawPill(int mode)
{
    float scale = 0.33f;  // one size for every mode: the smallest any label needs to fit
    for (int k = 0; k < NET_MODES; k++) scale = fminf(scale, fit(netLabels[k], 0.33f, 95 - 2 * PILL_END - 4));
    int w = 95 + (int)roundf(textWidth(netLabels[mode], scale) - textWidth(netLabels[0], 0.33f));
    if (w > 95) w = 95;
    int mid = w - 2 * PILL_END;
    hudPart(SB_PILL + mode, 0, PILL_END, 24, 1, 1);
    hudPart(SB_PILL + mode, PILL_END, 1, 24 + PILL_END, 1, mid);
    hudPart(SB_PILL + mode, PILL_END + 1, PILL_END, 24 + PILL_END + mid, 1, 1);
    // The system font, as there; T_NetMode_00 is grey (100) on the light Enabled pill.
    textMid(netLabels[mode], 24 + w / 2.0f + 1, 1, 16, scale, RGB(mode == NET_ENABLED ? 0x646464 : 0xFFFFFF), C2D_AlignCenter);
}

// The next character of UTF-8 text s, moving s past it; NULL if the font has none.
static const HudGlyph *hudNext(const char **s)
{
    uint32_t c = '?';
    ssize_t n = decode_utf8(&c, (const uint8_t *)*s);
    *s += n > 0 ? n : 1;
    return statusGlyph(&sprites, c);
}

static int hudWidth(const char *s)
{
    int w = 0;
    while (*s) {
        const HudGlyph *g = hudNext(&s);
        if (g) w += g->advance;
    }
    return w;
}

// Status bar text (UTF-8) in a box from x0 to x1: align 0 left, 1 centre, 2 right.
static void hudText(const char *s, int x0, int x1, int align)
{
    int x = align == 0 ? x0 : align == 1 ? (x0 + x1 - hudWidth(s)) / 2 : x1 - hudWidth(s);
    while (*s) {
        const HudGlyph *g = hudNext(&s);
        if (!g) continue;
        hudImage(SB_ICONS + (g - sprites.glyph), x + g->left, 3);  // y measured against a real console screenshot
        x += g->advance;
    }
}

// The date as the HOME Menu writes it with Date setting mode, from its lau_date format ("%d/%M (%w)").
static void formatDate(char *out, size_t n, const struct tm *t, int mode)
{
    char fmt[32];
    snprintf(fmt, sizeof fmt, "%s", mode == 2 ? "%w" : mode == 3 ? "" : dateFormat);
    // No weekday, as date_format() in patches/gen_patches.py: drop " (%w)", or "%w" with its comma and spaces.
    for (char *w; mode == 1 && (w = strstr(fmt, "%w"));) {
        char *from = w, *to = w + 2;
        if (w > fmt && w[-1] == '(' && *to == ')') {
            for (from--, to++; from > fmt && from[-1] == ' '; from--) {}
        } else {
            if (*to == ',') to++;
            while (*to == ' ') to++;
        }
        memmove(from, to, strlen(to) + 1);
    }
    for (size_t len = strlen(fmt); mode == 1 && len && fmt[len - 1] == ' ';) fmt[--len] = 0;
    if (mode == 1) memmove(fmt, fmt + strspn(fmt, " "), strlen(fmt + strspn(fmt, " ")) + 1);
    size_t k = 0;
    for (const char *f = fmt; *f && k + 1 < n; f++) {
        if (*f == '%' && f[1] == 'w') {
            k += snprintf(out + k, n - k, "%s", weekNames[t->tm_wday]);
            f++;
        } else if (*f == '%' && (f[1] == 'd' || f[1] == 'M')) {
            k += snprintf(out + k, n - k, "%02d", f[1] == 'd' ? t->tm_mday : t->tm_mon + 1);
            f++;
        } else {
            out[k++] = *f;
        }
        if (k >= n) k = n - 1;
    }
    out[k] = 0;
}

// The console's state, read once a second.
static struct {
    struct tm time;
    int net;           // NET_INTERNET..NET_DISABLED
    int signal;        // 0..3 bars
    int batteryLevel;  // 0..5, as the system reports it
    bool adapter, charging;
    int percent;       // -1 if unknown
    u32 steps;         // today
    int coins;         // Play Coins, -1 if unknown
} live = { .percent = -1, .coins = -1 };

static bool mcuOk, ptmOk, ndmOk;
static Handle cecd;  // StreetPass

// Whether StreetPass is busy, as the HOME Menu asks (its 0x653FC): cecd's GetCecStateAbbreviated, not idle.
static bool cecBusy(void)
{
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0xE, 0, 0);
    return cecd && R_SUCCEEDED(svcSendSyncRequest(cecd)) && R_SUCCEEDED(cmd[1]) && (u8)cmd[2] > 1;
}

static int readCoins(void)
{
    // Play Coins live in gamecoin.dat in the system's shared extdata.
    u32 path[3] = { MEDIATYPE_NAND, 0xF000000B, 0x00048000 };
    FS_Archive archive;
    Handle file;
    u16 coins = 0;
    u32 read = 0;
    if (R_FAILED(FSUSER_OpenArchive(&archive, ARCHIVE_SHARED_EXTDATA, (FS_Path){ PATH_BINARY, sizeof path, path })))
        return -1;
    if (R_SUCCEEDED(FSUSER_OpenFile(&file, archive, fsMakePath(PATH_ASCII, "/gamecoin.dat"), FS_OPEN_READ, 0))) {
        FSFILE_Read(file, &read, 4, &coins, sizeof coins);
        FSFILE_Close(file);
    }
    FSUSER_CloseArchive(archive);
    return read == sizeof coins ? coins : -1;
}

// Steps since midnight, as the HOME Menu counts them (its 0xEF1EC): 24 hours of history from midnight,
// added up, at most 99999. Not PTMU_GetStepHistory: libctru starts it at the current time and maps only
// half the buffer, so it reads 0.
static u32 stepsToday(time_t now)
{
    u16 hours[24] = { 0 };
    u64 midnight = (u64)((now - 946684800) / 86400) * 86400 * 1000;  // ms since 2000, local time
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0xB, 3, 2);
    cmd[1] = 24;
    cmd[2] = (u32)midnight;
    cmd[3] = (u32)(midnight >> 32);
    cmd[4] = IPC_Desc_Buffer(sizeof hours, IPC_BUFFER_W);
    cmd[5] = (u32)hours;
    if (R_FAILED(svcSendSyncRequest(*ptmuGetSessionHandle())) || R_FAILED(cmd[1])) return 0;
    u32 steps = 0;
    for (int i = 0; i < 24; i++) steps += hours[i];
    return steps > 99999 ? 99999 : steps;
}

static void readLive(void)
{
    time_t now = time(NULL);
    live.time = *gmtime(&now);  // the 3DS clock has no time zone: its time is the local time
    // The mode as the HOME Menu picks it (its 0xEF654): the network state byte says 2 Internet, 3/4/6 Local,
    // 7 Disabled. Otherwise Local while NDM gives the radio to local play; StreetPass while NDM leaves it
    // free or to StreetPass, cecd is busy and StreetPass is on in the settings (config block 0xD0000);
    // else Enabled. Internet and Local show the signal byte (0-3) as bars.
    u8 state = OS_SharedConfig->network_state;
    ndmExclusiveState ex = NDM_EXCLUSIVE_STATE_INFRASTRUCTURE;
    if (ndmOk) NDMU_GetExclusiveState(&ex);
    u16 streetPass = 1;  // the HOME Menu can't fail to read it; assume on if we can't
    CFGU_GetConfigInfoBlk2(sizeof streetPass, 0xD0000, &streetPass);
    live.net = state == 2 ? NET_INTERNET
             : state == 3 || state == 4 || state == 6 ? NET_LOCAL
             : state == 7 ? NET_DISABLED
             : ex == NDM_EXCLUSIVE_STATE_LOCAL_COMMUNICATIONS ? NET_LOCAL
             : (ex == NDM_EXCLUSIVE_STATE_NONE || ex == NDM_EXCLUSIVE_STATE_STREETPASS
                || ex == NDM_EXCLUSIVE_STATE_STREETPASS_DATA) && cecBusy() && streetPass ? NET_STREETPASS
             : NET_ENABLED;
    live.signal = osGetWifiStrength();
    // Plug, charging and the system's level, from the byte the HOME Menu reads (its 0xEEF70).
    u8 bat = OS_SharedConfig->led_battery, percent = 0;
    live.adapter = bat & 1;
    live.charging = bat >> 1 & 1;
    live.batteryLevel = bat >> 2 & 7;
    live.percent = mcuOk && R_SUCCEEDED(MCUHWC_GetBatteryLevel(&percent)) ? (percent > 100 ? 100 : percent) : -1;
    live.steps = ptmOk ? stepsToday(now) : 0;
}

// The status bar as the HOME Menu will draw it with these settings, from the console's real state.
// Positions are the installed layout's (x + 200). The HOME Menu's texts in the console's language.
static void drawStatusBar(void)
{
    const struct tm *t = &live.time;
    bool ampm = values[OPT_CLOCK] == 2;
    int dx = ampm ? -20 : 0;  // am/pm moves the clock and date left (patches/gen_patches.py)
    char date[48], hour[4], minutes[24], count[8];
    formatDate(date, sizeof date, t, values[OPT_DATE]);
    int h = t->tm_hour;
    if (values[OPT_CLOCK]) h = h % 12 ? h % 12 : 12;
    // By default the language's own format (patches/gen_patches.py, hours_format). The HOME Menu's formatter
    // prints %I as "%02d" ("09") and %H as "%2d" (" 9", space-padded).
    bool pad = values[OPT_ZERO] == 1 || (values[OPT_ZERO] == 0 && !strstr(hourFormat, "%H"));
    snprintf(hour, sizeof hour, pad ? "%02d" : "%2d", h);
    // The battery % patch writes "  82%", " 100%" or " Error" after the minutes.
    char battery[8] = "";
    if (values[OPT_PERCENT])
        snprintf(battery, sizeof battery, live.percent < 0 ? " Error" : live.percent == 100 ? " 100%%" : "  %d%%",
                 live.percent);
    snprintf(minutes, sizeof minutes, "%02d%s%s", t->tm_min, ampm ? (t->tm_hour < 12 ? "am" : "pm") : "", battery);

    int bars = live.signal > 3 ? 0 : live.signal;
    int waves = osGetTime() / 1000 % 4;  // NetAtnCnt: 0 to 3 waves, 60 frames each
    hudImage(live.net == NET_INTERNET                 ? SB_SIGNAL0 + bars
             : live.net == NET_LOCAL && bars           ? SB_LOCAL1 + bars - 1
             : live.net == NET_STREETPASS && waves     ? SB_WAVE1 + waves - 1
                                                       : SB_ANTENNA + live.net, 0, 1);
    drawPill(live.net);
    // Steps and Play Coins take turns every 6, 12 or 24 s, unless one is chosen.
    int mode = values[OPT_WALKCOIN];
    if (mode == 0) mode = (osGetTime() / (3000 << values[OPT_SPEED])) % 2 ? 2 : 1;
    if (mode != 3) {
        hudImage(mode == 2 ? SB_COIN : SB_WALK, 120, 0);
        snprintf(count, sizeof count, "%lu", mode == 2 ? (unsigned long)(live.coins < 0 ? 0 : live.coins)
                                                       : (unsigned long)live.steps);
        hudText(count, 139, 189, 0);
    }
    hudText(date, 181 + dx, 273 + dx, 2);
    hudText(hour, 278 + dx, 298 + dx, 2);  // T_TimeL_00 is right-aligned: "2:34", not "2 :34"
    if (values[OPT_COLON] || t->tm_sec % 2 == 0) hudText(":", 296 + dx, 303 + dx, 1);  // shown on even seconds
    hudText(minutes, 305 + dx, 368, 0);
    // Battery, as the HOME Menu draws it (its 0xEF538 and the once-a-second 0x17CC74): plugged in, the
    // charging glow on odd seconds and the plug on even ones, or the charged plug. Otherwise level 0-2 is
    // one orange bar (blinking at 0-1: hidden on odd seconds) and 3-5 two to four bars. The level is the
    // system's, or with "25% per bar" one bar for each full 25% (statusbatteryicon.s).
    int level = live.batteryLevel;
    if (values[OPT_ICON] && live.percent >= 0) {
        int p = live.percent;
        level = p > 75 ? 5 : p > 50 ? 4 : p > 25 ? 3 : p > 5 ? 2 : p > 1 ? 1 : 0;
    }
    bool odd = t->tm_sec % 2;
    if (live.adapter)
        hudImage(!live.charging ? SB_BATFULL : odd ? SB_BATGLOW : SB_BATPLUG, 368, 0);
    else if (level > 1 || !odd)
        // Low battery red: 5% or less as the % reads it (lowbat.s), or levels 0-1 when there is no reading.
        hudImage(level <= 2 && values[OPT_LOWBAT] && (live.percent > 0 ? live.percent <= 5 : level <= 1)
                 ? SB_BATRED : SB_BATTERY0 + (level > 2 ? level - 2 : 0), 368, 0);
}

// --- Screens ---------------------------------------------------------------------------------------

// Bottom screen list, as 3dsDL's lists: a recess with rows 25 px tall every 31 px.
#define LIST_X 8
#define LIST_W 304
#define LIST_BOTTOM 204
#define ROW_H 25
#define PITCH 31
#define ROW_X 15
#define ROW_W 276
static float listTop, scroll;

static float rowY(int i) { return listTop + 4 + 2 + i * PITCH - scroll; }
static float viewH(void) { return LIST_BOTTOM - listTop - 8; }
static float maxScroll(void) { return fmaxf(0, 2 + NUM_OPTIONS * PITCH - (PITCH - ROW_H) + 2 - viewH()); }

static char regionName[64];  // and the app's version; set at start

static void drawTop(int cursor, const char *status, u32 statusColor)
{
    C2D_DrawRectangle(0, 0, 0, 400, 240, RGB(0xF2EBB2), RGB(0xF2EBB2), RGB(0xF2E9A3), RGB(0xF2E9A3));
    if (hudReady) drawStatusBar();
    textMid("Menu Tweaks", 200, 37 - lineHeight(T_TITLE) / 2, lineHeight(T_TITLE), T_TITLE, C_ACCENT, C2D_AlignCenter);
    for (float x = 18; x <= 382; x += 8) C2D_DrawCircleSolid(x, 57, 0, 1.4f, RGB(0xB0A66E));

    // The panel: what is selected, as tag rows, and what it does.
    const float px = 17, py = 69, pw = 366, ph = 136;
    fillRound(px, py, pw, ph, 5, ALL, RGB(0xDCD49A));
    const char *tags[] = { L->option, L->setting };
    const char *facts[] = { L->names[cursor], L->choices[cursor][values[cursor]] };
    float tagW = 76, y = py + 18;
    for (int i = 0; i < 2; i++, y += 26) {
        fillRound(px + 18, y, tagW, 20, 5, ALL, C_TAG);
        textMid(tags[i], px + 18 + tagW / 2, y, 20, T_TAG, RGB(0xFFFFFF), C2D_AlignCenter);
        textMid(facts[i], px + 18 + tagW + 10, y, 20, fit(facts[i], T_SMALL, pw - 46 - tagW), C_INK, 0);
    }
    // Smaller when a long translation would run past the panel; measured once per option.
    static int helpFor = -1;
    static float helpScale;
    if (helpFor != cursor) helpScale = fitWrapped(L->help[cursor], T_SMALL, pw - 36, py + ph - 4 - (y + 6)), helpFor = cursor;
    C2D_Text t;
    C2D_TextParse(&t, textBuf, L->help[cursor]);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, px + 18, y + 6, 0, helpScale * TEXT_BOOST, helpScale * TEXT_BOOST,
                 C_MUTED, pw - 36);
    text(regionName, 17, 212, T_SMALL, C_MUTED, 0);
    float statusW = 366 - textWidth(regionName, T_SMALL) - 12;
    textMid(status, 383, 212 - 1, lineHeight(T_SMALL), fit(status, T_SMALL, statusW), statusColor, C2D_AlignRight);
}

static bool supported;  // this console's HOME Menu can be patched; if not, X only removes the patches

// The code patches are for HOME Menu 11.17: title version 29.x in Europe, 30.x in the US (its exheader's remaster version). Its layout
// and font can stay the same across versions, so they alone don't prove the code matches. If the version
// can't be read, the layout and font check decides, as before.
static bool homeCodeMatches(void)
{
    u64 tid = 0x0004003000000000ULL | menu->title;
    AM_TitleEntry e;
    if (R_FAILED(amInit())) return true;
    bool ok = R_FAILED(AM_GetTitleInfo(MEDIATYPE_NAND, 1, &tid, &e)) || e.version >> 10 == menu->version;
    amExit();
    return ok;
}

enum { POP_NONE, POP_LUMA, POP_REAPPLY, POP_OTHERMODS };
static int popup;            // shown over the app; the Luma one first
static bool reapplyPending;  // the installed patches are from an older version: Y (or the popup) reapplies

// The Y tab: 1 update the app, 2 reapply the patches, 0 none.
static int yTab(void) { return upd.state == UPD_AVAILABLE ? 1 : supported && reapplyPending ? 2 : 0; }

static void drawBottom(int cursor)
{
    C2D_DrawRectangle(0, 0, 0, 320, 240, RGB(0xF1E9A3), RGB(0xF1E9A3), RGB(0xF0E694), RGB(0xF0E694));
    textMid(L->heading, 160, 2, lineHeight(T_SMALL), T_SMALL, RGB(0x63593F), C2D_AlignCenter);
    Stop recess[] = { { 0, RGB(0xC9C08A) }, { 0.04f, RGB(0xD9D3A0) }, { 1, RGB(0xD9D3A0) } };
    fillShape(LIST_X, listTop, LIST_W, LIST_BOTTOM - listTop, 8, ALL, recess, 3);

    clip(LIST_X, listTop + 4, LIST_W, viewH());
    for (int i = 0; i < NUM_OPTIONS; i++) {
        float y = rowY(i);
        Stop edge[] = { { 0, RGB(0xC3BA92) }, { 1, RGB(0xA69C6E) } };
        Stop face[] = { { 0, RGB(0xFEFCF4) }, { 1, RGB(0xEEEBDF) } };
        fillShape(ROW_X - 1, y - 1, ROW_W + 2, ROW_H + 2.5f, 9, ALL, edge, 2);
        fillShape(ROW_X, y, ROW_W, ROW_H, 8, ALL, face, 2);
        textMid(L->names[i], ROW_X + 9, y, ROW_H, fit(L->names[i], T_ROW, ROW_W / 2 - 13), C_INK, 0);
        // The value in the right half: tap its left side to go back, its right side to go on.
        float vx = ROW_X + ROW_W / 2, vw = ROW_W / 2 - 6;
        if (supported) {  // shaded halves: a tap on the left goes back, on the right goes on
            fillRound(vx - 4, y + 2, vw / 2 + 4, ROW_H - 4, 6, ALL, RGB(0xF1EDE0));
            fillRound(vx + vw / 2, y + 2, vw / 2 + 4, ROW_H - 4, 6, ALL, RGB(0xE9E4D2));
            textMid("<", vx, y, ROW_H, T_ROW, C_MUTED, 0);
            textMid(">", vx + vw, y, ROW_H, T_ROW, C_MUTED, C2D_AlignRight);
        }
        const char *value = L->choices[i][values[i]];
        float scale = fit(value, T_ROW, vw - 2 * textWidth("<", T_ROW) - 8);
        textMid(value, vx + vw / 2, y, ROW_H, scale, values[i] && supported ? C_ACCENT : C_MUTED, C2D_AlignCenter);
        if (values[i] != saved[i]) {  // changed since the last save: underlined
            float w = textWidth(value, scale);
            C2D_DrawRectangle(vx + (vw - w) / 2, y + ROW_H - 5, 0, w, 2, C_WARN, C_WARN, C_WARN, C_WARN);
        }
        if (i == cursor) drawFocus(ROW_X, y, ROW_W, ROW_H, 8);
    }
    unclip();

    // Scroll bar: a track and a thumb, as the system lists have.
    float track = viewH() - 8, content = track + maxScroll();
    float thumbH = fmaxf(16, track * track / content), thumbY = listTop + 8 + (track - thumbH) * scroll / fmaxf(1, maxScroll());
    C2D_DrawRectSolid(300, listTop + 8, 0, 2, track, RGB(0xA79D70));
    fillRound(296, thumbY - 1, 10, thumbH + 2, 5, ALL, RGB(0x9A916A));
    fillRound(297, thumbY, 8, thumbH, 4, ALL, RGB(0xFBF9F0));

    int yt = yTab();
    if (yt) {  // U+E003: the Y button; U+E002: the X button
        drawTab(0, 100, TOP_RIGHT, L->quit, "START", false, false);
        drawTab(104, 100, TOP_LEFT | TOP_RIGHT, yt == 1 ? L->updateTab : L->reapplyTab, "\xEE\x80\x83", true, true);
        drawTab(208, 112, TOP_LEFT, supported ? L->save : L->removeTab, "\xEE\x80\x82", true, false);
    } else {
        drawTab(0, 126, TOP_RIGHT, L->quit, "START", false, false);
        drawTab(170, 150, TOP_LEFT, supported ? L->save : L->removeTab, "\xEE\x80\x82", true, false);
    }
}

// True only if Luma's config says so: no file or no key (old Luma, other firmware) stays quiet.
static bool gamePatchingOff(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    int on = -1;
    while (fgets(line, sizeof line, f)) sscanf(line, " enable_game_patching = %d", &on);
    fclose(f);
    return on == 0;
}

static void drawPopup(const char *title, const char *body, const char *keys)
{
    const float x = 17, y = 16, w = 366, h = 208;
    C2D_DrawRectSolid(0, 0, 0, 400, 240, RGBA(0x000000, 0x80));
    fillRound(x, y, w, h, 8, ALL, RGB(0xFEFCF4));
    textMid(title, 200, y + 8, 28, fit(title, T_TAB, w - 24), C_WARN, C2D_AlignCenter);
    static const char *scaledFor;
    static float scale;
    if (scaledFor != body) scale = fitWrapped(body, T_SMALL, w - 36, h - 74), scaledFor = body;
    C2D_Text t;
    C2D_TextParse(&t, textBuf, body);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, x + 18, y + 42, 0, scale * TEXT_BOOST, scale * TEXT_BOOST,
                 C_INK, w - 36);
    textMid(keys, 200, y + h - 30, 24, fit(keys, T_SMALL, w - 24), C_ACCENT, C2D_AlignCenter);
}

static void drawCurrentPopup(void)
{
    static char keys[96];
    if (popup == POP_LUMA) drawPopup(L->patchingOffTitle, L->patchingOffBody, "\xEE\x80\x80: OK");  // U+E000: A
    // U+E000 and U+E001: the A and B buttons.
    else if (popup == POP_REAPPLY)
        snprintf(keys, sizeof keys, "\xEE\x80\x80: %s    \xEE\x80\x81: %s", L->reapplyTab, L->later),
        drawPopup(L->reapplyTitle, L->reapplyBody, keys);
    else snprintf(keys, sizeof keys, "\xEE\x80\x80: %s    \xEE\x80\x81: %s", L->saveAnyway, L->cancel),
         drawPopup(L->otherModsTitle, L->otherModsBody, keys);
}

static void draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom, int cursor, const char *status, u32 statusColor)
{
    C2D_TextBufClear(textBuf);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(top, RGB(0xF2EBB2));
    C2D_SceneBegin(top);
    drawTop(cursor, status, statusColor);
    if (popup) drawCurrentPopup();
    C2D_TargetClear(bottom, RGB(0xF1E9A3));
    C2D_SceneBegin(bottom);
    drawBottom(cursor);
    if (popup) C2D_DrawRectSolid(0, 0, 0, 320, 240, RGBA(0x000000, 0x80));
    C3D_FrameEnd(0);
}

// "29pm 100%" pushes the clock 20 px left, into a full-length date.
static bool ampmClash(void) { return values[OPT_CLOCK] == 2 && values[OPT_DATE] == 0; }

// The status line while there are unsaved changes.
static void showUnsaved(const char **status, u32 *color)
{
    *status = ampmClash() ? L->ampmDate : L->notSaved;
    *color = ampmClash() ? C_ERR : C_WARN;
}

static void change(int i, int step)
{
    values[i] = (values[i] + step + counts[i]) % counts[i];
}

// Scrolls so row i is in view.
static void reveal(int i)
{
    float top = rowY(i) + scroll - (listTop + 4), bottom = top + ROW_H + 4;
    if (top - 4 < scroll) scroll = fmaxf(0, top - 4);
    if (bottom > scroll + viewH()) scroll = fminf(maxScroll(), bottom - viewH());
}

// The update's download progress, drawn while it runs.
static C3D_RenderTarget *topTarget, *bottomTarget;
static int drawCursor;
static void showDownload(int percent)
{
    char s[96];
    snprintf(s, sizeof s, "%s %d%%", L->updating, percent);
    draw(topTarget, bottomTarget, drawCursor, s, C_MUTED);
}

int main(int argc, char **argv)
{
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    C2D_Init(16384);  // shapes are drawn a pixel row at a time
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    textBuf = C2D_TextBufNew(4096);  // fit() measures text too
    measureBuf = C2D_TextBufNew(256);
    fontLine = fontGetInfo(fontGetSystemFont())->lineFeed * 30.0f / fontGetGlyphInfo(fontGetSystemFont())->cellHeight;
    listTop = ceilf(3 + lineHeight(T_SMALL));
    romfsInit();
    cfguInit();
    u8 region = 0xFF;
    CFGU_SecureInfoGetRegion(&region);
    if (region == CFG_REGION_USA) menu = &menuUSA;  // before anything reads the HOME Menu or its folder
    u8 language = CFG_LANGUAGE_EN;
    CFGU_GetSystemLanguage(&language);
    L = languageFor(language);
    updStart(!envIsHomebrew());
    patchHash = hashFiles("romfs:/", 2166136261u);
    srvGetServiceHandle(&cecd, "cecd:u");
    ndmOk = R_SUCCEEDED(ndmuInit());
    ptmOk = R_SUCCEEDED(ptmuInit());
    mcuOk = R_SUCCEEDED(mcuHwcInit());
    live.coins = readCoins();
    readLive();
    u64 lastRead = osGetTime();

    snprintf(regionName, sizeof regionName, "%s, v" APP_VERSION, region < 7 ? L->regions[region] : L->unknownRegion);
    supported = region == CFG_REGION_EUR || region == CFG_REGION_USA;

    // The HOME Menu's own files, read from the console: the app ships only our changes to them.
    Result homeRc = supported ? openHome() : 0;
    bool home = supported && R_SUCCEEDED(homeRc);
    static char cantRead[128];
    snprintf(cantRead, sizeof cantRead, "%s (%08lX)", L->cantRead, homeRc);
    if (home) {
        hudBase = buildFile("hud_LZ.bin", true, "romfs:/hud.dif", &hudSize);
        fontData = buildFile("font/Hud_JP.bcfnt", false, "romfs:/font.dif", &fontSize);
        readHomeTexts();
    }
    const char *status = region == CFG_REGION_JPN ? L->japan
                       : !supported ? L->euOnly
                       : !home ? cantRead
                       : !hudBase || !fontData || !homeCodeMatches() ? L->badVersion : "";
    supported = supported && hudBase && fontData && status[0] == 0;
    hudReady = supported && statusSpritesBuild(&sprites, hudBase, hudSize, fontData, fontSize) && hudAtlas();

    loadConfig();
    memcpy(saved, values, sizeof saved);
    int cursor = 0;
    u32 statusColor = supported ? C_MUTED : C_ERR;
    // Installed patches from another version of this app: ask to install this version's.
    bool anyOn = false;
    for (int i = 0; i < NUM_OPTIONS; i++) anyOn |= values[i] != 0;
    if (supported && anyOn && installedHash != patchHash) { status = L->patchesChanged; statusColor = C_WARN; }
    reapplyPending = supported && anyOn && installedHash != patchHash;
    popup = supported && gamePatchingOff("sdmc:/luma/config.ini") ? POP_LUMA : reapplyPending ? POP_REAPPLY : POP_NONE;
    static char updateMsg[128];
    bool updateShown = false;
    topTarget = top, bottomTarget = bottom;
    touchPosition start = { 0 }, last = { 0 };
    bool dragging = false, dirty = false, quitArmed = false;

    while (aptMainLoop()) {
        if (osGetTime() - lastRead >= 1000) { readLive(); lastRead = osGetTime(); }
        // A newer release: say so once, unless something more pressing is on the status line.
        if (upd.state == UPD_AVAILABLE && !updateShown && (!*status || status == L->patchesChanged)) {
            snprintf(updateMsg, sizeof updateMsg, L->updateFound, upd.version);
            status = updateMsg; statusColor = C_ACCENT;
            updateShown = true;
        }
        hidScanInput();
        u32 k = hidKeysDown(), held = hidKeysHeld(), up = hidKeysUp();
        bool reapplyNow = false;
        if (popup) {  // a tap closes on release, so it can't press what's underneath
            bool a = k & KEY_A, tap = up & KEY_TOUCH;
            if (popup == POP_LUMA && (a || tap)) popup = reapplyPending ? POP_REAPPLY : POP_NONE;
            else if (popup != POP_LUMA && (a || tap || (k & KEY_B))) popup = POP_NONE, reapplyNow = a;
            if (!reapplyNow) { draw(top, bottom, cursor, status, statusColor); continue; }
            k = up = 0;  // the A that answered the popup does nothing else
        }
        int ytab = yTab();
        bool save = (k & KEY_X) || reapplyNow, quit = k & KEY_START, yPress = k & KEY_Y;
        int step = (k & (KEY_RIGHT | KEY_A)) ? 1 : (k & KEY_LEFT) ? -1 : 0;
        touchPosition t;
        hidTouchRead(&t);
        if (k & KEY_TOUCH) { start = last = t; dragging = false; }
        if (held & KEY_TOUCH) {
            // A drag in the list scrolls it; a tap (released where it started) presses.
            if (start.py > listTop && start.py < LIST_BOTTOM && abs(t.py - start.py) > 4) dragging = true;
            if (dragging) scroll = fminf(maxScroll(), fmaxf(0, scroll - (t.py - last.py)));
            last = t;
        }
        if ((up & KEY_TOUCH) && !dragging) {
            t = last;
            if (t.py >= 209 && ytab) {  // three tabs: Quit, Y, Save
                quit |= t.px < 100;
                yPress |= t.px >= 104 && t.px < 204;
                save |= t.px >= 208;
            } else if (t.py >= 209) {
                quit |= t.px < 126;
                save = t.px >= 170;
            } else if (t.py > listTop + 4 && t.py < LIST_BOTTOM - 4) {
                for (int i = 0; i < NUM_OPTIONS; i++) {
                    if (t.py < rowY(i) - 3 || t.py >= rowY(i) + ROW_H + 3) continue;
                    cursor = i;
                    float vx = ROW_X + ROW_W / 2;
                    if (t.px >= vx) step = t.px < vx + (ROW_W / 2 - 6) / 2 ? -1 : 1;
                }
            }
        }
        if (quit) {
            if (!dirty || quitArmed) break;
            quitArmed = true;
            status = L->quitAgain; statusColor = C_WARN;
        } else if (quitArmed && ((k & ~KEY_TOUCH) || (up & KEY_TOUCH))) {  // a touch counts once released
            quitArmed = false;
            showUnsaved(&status, &statusColor);
        }
        if (yPress && ytab == 2) save = true;  // reapply: the same as saving
        if (yPress && ytab == 1) {
            drawCursor = cursor;
            const char *path = !upd.cia && argc > 0 && !strncmp(argv[0], "sdmc:", 5) ? argv[0] : "sdmc:/3ds/menu-tweaks.3dsx";
            showDownload(0);
            if (!updInstall(path, showDownload)) {
                status = L->updateFailed; statusColor = C_ERR;
            } else if (upd.cia) {
                draw(top, bottom, cursor, L->updatedRestart, C_OK);
                updRelaunch();
                while (aptMainLoop()) gspWaitForVBlank();
                break;
            } else {
                status = L->updatedAgain; statusColor = C_OK;
                upd.state = UPD_NONE;
            }
        }
        if (k & KEY_DOWN) { cursor = (cursor + 1) % NUM_OPTIONS; reveal(cursor); }
        if (k & KEY_UP) { cursor = (cursor + NUM_OPTIONS - 1) % NUM_OPTIONS; reveal(cursor); }
        if (step && supported) {
            change(cursor, step);
            reveal(cursor);
            dirty = memcmp(values, saved, sizeof saved) != 0;  // stepping back to the saved value is not a change
            if (dirty) showUnsaved(&status, &statusColor);
            else if (status == L->notSaved || status == L->ampmDate) status = "", statusColor = C_MUTED;
        }
        // Another mod's files would be replaced (or removed): ask first. A confirmed popup sets reapplyNow.
        if (save && !reapplyNow && !(supported && ampmClash()) && otherMods()) { popup = POP_OTHERMODS; save = false; }
        if (save && !supported) {
            // An earlier install stays on the SD card, so let it be removed. The choices are kept.
            removePatches();
            bool ok = saveConfig(0);
            status = ok ? L->removed : L->writeFailed; statusColor = ok ? C_OK : C_ERR;
        } else if (save && ampmClash()) {
            status = L->ampmDate; statusColor = C_ERR;
        } else if (save) {
            draw(top, bottom, cursor, L->saving, C_MUTED);
            if (!install()) {
                status = L->writeFailed; statusColor = C_ERR;
            } else if (R_SUCCEEDED(ptmSysmInit())) {
                // Changes apply once the HOME Menu reloads. ptm:sysm reboots right away (Luma allows it).
                draw(top, bottom, cursor, L->restarting, C_OK);
                PTMSYSM_RebootAsync(0);
                ptmSysmExit();
                while (aptMainLoop()) gspWaitForVBlank();
                break;
            } else {
                status = L->restartYourself; statusColor = C_OK;
                dirty = false, reapplyPending = false;
                memcpy(saved, values, sizeof saved);
            }
        }
        draw(top, bottom, cursor, status, statusColor);
    }

    updStop();
    if (mcuOk) mcuHwcExit();
    if (ptmOk) ptmuExit();
    if (cecd) svcCloseHandle(cecd);
    if (ndmOk) ndmuExit();
    if (hudReady) C3D_TexDelete(&hudTex);
    statusSpritesFree(&sprites);
    C2D_TextBufDelete(textBuf);
    C2D_TextBufDelete(measureBuf);
    C2D_Fini();
    C3D_Fini();
    closeHome();
    cfguExit();
    free(hudBase);
    free(fontData);
    romfsExit();
    gfxExit();
    return 0;
}
