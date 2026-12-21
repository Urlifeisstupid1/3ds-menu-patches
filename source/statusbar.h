// The status bar preview's pictures, made from the HOME Menu's own layout textures and font (as the
// console has them, with our diffs applied): the icons as the layout puts them together (mirrored
// halves, the layout's colours) and every character of the font. Plain C, testable on a PC.
#pragma once
#include <stdbool.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int w, h; uint32_t *px; } Pic;  // pixels 0xRRGGBBAA, rows top to bottom

// Network modes, in the order of the HOME Menu's texts (lau_connect0..4) and its NetMode animation frames.
enum { NET_INTERNET, NET_STREETPASS, NET_LOCAL, NET_ENABLED, NET_DISABLED, NET_MODES };

// SB_SIGNAL0..3: Internet with 0 to 3 bars. SB_ANTENNA + mode: each mode with no bars.
// SB_WAVE1..3: StreetPass with 1 to 3 waves. SB_LOCAL1..3: Local with 1 to 3 bars. SB_BATTERY0..3 and SB_BATGLOW..SB_BATFULL: the Bat animation's
// frames 0 to 6 (1 orange bar, 2 to 4 blue bars; charging: orange glow and plug, taking turns; charged)
// and the low-battery bar in red (lowbat.s sets the one bar red at levels 0-1).
// SB_PILL + mode: the mode pill's ends and one middle column (PILL_KIT wide, see drawPill).
enum { SB_SIGNAL0, SB_SIGNAL1, SB_SIGNAL2, SB_SIGNAL3, SB_ANTENNA, SB_PILL = SB_ANTENNA + NET_MODES,
       SB_WALK = SB_PILL + NET_MODES, SB_COIN,
       SB_BATTERY0, SB_BATTERY1, SB_BATTERY2, SB_BATTERY3, SB_BATGLOW, SB_BATPLUG, SB_BATFULL, SB_BATRED, SB_WAVE1, SB_WAVE2, SB_WAVE3, SB_LOCAL1, SB_LOCAL2, SB_LOCAL3, SB_ICONS };
enum { PILL_END = 9, PILL_KIT = 2 * PILL_END + 1 };

typedef struct { uint16_t code; Pic pic; int left, advance; } HudGlyph;  // drawn at pen + left; pen moves by advance

#define SB_GLYPHS 128  // the status bar font has 75 characters
typedef struct {
    Pic icon[SB_ICONS];
    HudGlyph glyph[SB_GLYPHS];
    int glyphs;
} StatusSprites;

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

static Pic picNew(int w, int h)
{
    Pic p = { w, h, calloc((size_t)w * h, 4) };
    return p;
}
#define PX(p, x, y) ((p).px[(y) * (p).w + (x)])
#define RGBA32(r, g, b, a) ((uint32_t)(r) << 24 | (uint32_t)(g) << 16 | (uint32_t)(b) << 8 | (uint32_t)(a))
#define CH(v, k) (((v) >> (24 - 8 * (k))) & 0xFF)  // channel k: 0 r, 1 g, 2 b, 3 a

// (L, A) of texture pixel (x, y): 8x8 tiles, Morton order inside. The luminance/alpha formats the
// status bar uses: L8 0, A8 1, LA4 2, LA8 3, L4 12, A4 13 (BCLIM numbering; BCFNT's LA4 is 9).
static bool texel(const uint8_t *d, size_t size, int w, int fmt, int x, int y, int *l, int *a)
{
    int m = 0;
    for (int b = 0; b < 3; b++) m |= ((x >> b) & 1) << (2 * b) | ((y >> b) & 1) << (2 * b + 1);
    size_t i = ((size_t)(y / 8) * (w / 8) + x / 8) * 64 + m;
    if (fmt == 12 || fmt == 13) {
        if (i / 2 >= size) return false;
        int v = (d[i / 2] >> (4 * (i & 1))) & 15;
        *l = fmt == 13 ? 255 : v * 17;
        *a = fmt == 13 ? v * 17 : 255;
    } else if (fmt == 0 || fmt == 1 || fmt == 2 || fmt == 9) {
        if (i >= size) return false;
        int v = d[i];
        if (fmt == 2 || fmt == 9) { *l = (v >> 4) * 17; *a = (v & 15) * 17; }
        else { *l = fmt == 1 ? 255 : v; *a = fmt == 1 ? v : 255; }
    } else if (fmt == 3) {
        if (2 * i + 1 >= size) return false;
        *l = d[2 * i + 1];
        *a = d[2 * i];
    } else {
        return false;
    }
    return true;
}

// A layout texture (timg/<name>.bclim in the DARC) as grey pixels with its alpha.
static Pic layoutTexture(const uint8_t *hud, size_t size, const char *name)
{
    Pic none = { 0 };
    if (size < 0x20 || memcmp(hud, "darc", 4)) return none;
    uint32_t table = rd32(hud + 0x10);
    if (table + 12 > size) return none;
    uint32_t nodes = rd32(hud + table + 8), names = table + nodes * 12;
    if (names > size) return none;
    for (uint32_t k = 0; k < nodes; k++) {
        const uint8_t *n = hud + table + k * 12;
        uint32_t word = rd32(n), off = rd32(n + 4), len = rd32(n + 8), at = names + (word & 0xFFFFFF);
        if (word >> 24) continue;  // a folder
        size_t c = 0;
        while (name[c] && at + 2 * c + 1 < size && rd16(hud + at + 2 * c) == (uint8_t)name[c]) c++;
        if (name[c] || at + 2 * c + 1 >= size || rd16(hud + at + 2 * c) || off > size || len > size - off || len < 0x28)
            continue;
        const uint8_t *f = hud + off, *footer = f + len - 0x28;
        int w = rd16(footer + 0x1C), h = rd16(footer + 0x1E), fmt = rd32(footer + 0x20);
        Pic p = picNew(w, h);
        for (int y = 0; p.px && y < h; y++)
            for (int x = 0; x < w; x++) {
                int l, a;
                if (!texel(f, len, w, fmt, x, y, &l, &a)) { free(p.px); return none; }
                PX(p, x, y) = RGBA32(l, l, l, a);
            }
        return p;
    }
    return none;
}

static Pic crop(Pic s, int x0, int y0, int x1, int y1)
{
    Pic p = picNew(x1 - x0, y1 - y0);
    for (int y = y0; p.px && y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (x >= 0 && y >= 0 && x < s.w && y < s.h) PX(p, x - x0, y - y0) = PX(s, x, y);
    return p;
}

// The texture holds one half; the pane mirrors it (sideways or downwards).
static Pic mirror(Pic s, bool down)
{
    Pic p = picNew(down ? s.w : 2 * s.w, down ? 2 * s.h : s.h);
    for (int y = 0; p.px && y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            PX(p, x, y) = PX(s, x, y);
            if (down) PX(p, x, 2 * s.h - 1 - y) = PX(s, x, y);
            else PX(p, 2 * s.w - 1 - x, y) = PX(s, x, y);
        }
    return p;
}

static int div255(int v) { v += 128; return ((v >> 8) + v) >> 8; }

// Paints colour c (its alpha ignored) over pixel (x, y) with coverage m (0..255), as the GPU does: a
// transparent pixel takes c's colour, not a mix with its own black (that made grey edges).
static void blend(Pic p, int x, int y, uint32_t c, int m)
{
    uint32_t d = PX(p, x, y);
    int da = div255(CH(d, 3) * (255 - m)), a = m + da, o[3];
    for (int k = 0; k < 3; k++) o[k] = a ? (CH(c, k) * m + CH(d, k) * da + a / 2) / a : 0;
    PX(p, x, y) = RGBA32(o[0], o[1], o[2], a);
}

static int alphaAt(Pic m, int x, int y)
{
    x = x < 0 ? 0 : x >= m.w ? m.w - 1 : x;  // edges repeat
    y = y < 0 ? 0 : y >= m.h ? m.h - 1 : y;
    return CH(PX(m, x, y), 3);
}

// One colour through a mask's alpha, with a 1 px edge colour around it (edge 0: none).
static Pic tint(Pic m, uint32_t color, uint32_t edge)
{
    Pic p = picNew(m.w, m.h);
    for (int y = 0; p.px && y < m.h; y++)
        for (int x = 0; x < m.w; x++) {
            int grow = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (alphaAt(m, x + dx, y + dy) > grow) grow = alphaAt(m, x + dx, y + dy);
            if (edge) blend(p, x, y, edge, grow);
            blend(p, x, y, color, CH(PX(m, x, y), 3));
        }
    return p;
}

// Colours a picture as a layout material does: each pixel's brightness picks between the material's
// black and white colours (0xRRGGBBAA), so a white glyph with a dark edge can come out dark with no edge.
static void material(Pic p, uint32_t black, uint32_t white)
{
    for (int i = 0; p.px && i < p.w * p.h; i++) {
        int l = CH(p.px[i], 0), c[4];
        for (int k = 0; k < 4; k++) c[k] = (CH(black, k) * (255 - l) + CH(white, k) * l + 127) / 255;
        p.px[i] = RGBA32(c[0], c[1], c[2], (c[3] * CH(p.px[i], 3) + 127) / 255);
    }
}

// Numbers each separate shape (touching pixels, diagonals too) from left to right: label[y * w + x] is
// 0, 1, 2... or -1 where clear. Returns how many. For the bars and waves, which overlap column by column.
static int shapes(Pic p, int8_t *label)
{
    int n = 0, stack[256];
    for (int i = 0; i < p.w * p.h; i++) label[i] = -1;
    for (int x = 0; x < p.w; x++)
        for (int y = 0; y < p.h; y++) {
            if (label[y * p.w + x] >= 0 || !CH(PX(p, x, y), 3) || n > 100) continue;
            int top = 0;
            label[y * p.w + x] = n;
            stack[top++] = y * p.w + x;
            while (top) {
                int i = stack[--top], cx = i % p.w, cy = i / p.w;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int nx = cx + dx, ny = cy + dy, j = ny * p.w + nx;
                        if (nx < 0 || ny < 0 || nx >= p.w || ny >= p.h || label[j] >= 0 || !CH(PX(p, nx, ny), 3)) continue;
                        label[j] = n;
                        stack[top++] = j;
                    }
            }
            n++;
        }
    return n;
}

static void buildIcons(StatusSprites *s, const uint8_t *hud, size_t size)
{
    // Signal: symbol (6x16, the middle of an 8 px texture) and what goes right of it, in the mode's colour
    // with a white edge. P_NetAntL/R_00's TEV picks the colour from the material's colours by the mode:
    // buffer colour (Internet), konst 1 (StreetPass), 3 (Local), 2 (Enabled), 0 (Disabled). NetAtn's frames:
    // 0-3 Internet with 0-3 bars, 4-7 Local (the pair HudNetAtnL_12) with 0-3 bars, 8 Enabled (the dotted
    // HudNetAtnL_13), 9 Disabled (dotted, with a crossed box); NetAtnCnt: StreetPass, a person with 0-3
    // waves. Unlit bars show faintly behind (grey 90 at a quarter, measured on console screenshots).
    static const uint32_t antenna[NET_MODES] = { 0x28B4F0FF, 0x50DC3CFF, 0xF0783CFF, 0x787878FF, 0x808080FF };
    Pic sym = layoutTexture(hud, size, "HudNetAtnL_10.bclim"), person = layoutTexture(hud, size, "HudNetAtnL_11.bclim"),
        dot = layoutTexture(hud, size, "HudNetAtnL_13.bclim"), pair = layoutTexture(hud, size, "HudNetAtnL_12.bclim"), bars = layoutTexture(hud, size, "HudNetAtnR_10.bclim"),
        waves = layoutTexture(hud, size, "HudNetAtnR_11.bclim"), off = layoutTexture(hud, size, "HudNetAtnR_12.bclim");
    int8_t barShape[256], waveShape[256];
    bool ok = bars.w * bars.h <= 256 && waves.w * waves.h <= 256 && shapes(bars, barShape) == 3 && shapes(waves, waveShape) == 3;
    for (int k = 0; k < SB_ICONS && ok; k++) {
        int mode = k < SB_ANTENNA ? NET_INTERNET : k < SB_PILL ? k - SB_ANTENNA : k >= SB_LOCAL1 ? NET_LOCAL
                 : k >= SB_WAVE1 ? NET_STREETPASS : -1;
        if (mode < 0) continue;
        int i = k < SB_ANTENNA ? k : k >= SB_LOCAL1 ? k - SB_LOCAL1 + 1 : k >= SB_WAVE1 ? k - SB_WAVE1 + 1 : 0;
        Pic left = mode >= NET_ENABLED ? dot : mode == NET_STREETPASS ? person : mode == NET_LOCAL ? pair : sym;
        Pic right = mode == NET_DISABLED ? off : mode == NET_STREETPASS ? waves : bars;
        if (!left.px || left.w != 8 || left.h != 16 || !right.px || right.w > 18 || right.h != 16) continue;
        Pic m = picNew(25, 18);
        for (int y = 0; y < 16 && m.px; y++) {
            for (int x = 1; x < 7; x++) PX(m, x, y + 1) = PX(left, x, y);
            for (int x = 0; x < right.w; x++)  // the first i shapes, or all of the crossed box
                if (mode == NET_DISABLED || (mode == NET_STREETPASS ? waveShape : barShape)[y * right.w + x] < i)
                    PX(m, x + 7, y + 1) = PX(right, x, y);
        }
        s->icon[k] = tint(m, antenna[mode], RGBA32(255, 255, 255, 255));  // at (0, 1)
        free(m.px);
        for (int y = 0; y < 16 && s->icon[k].px && (mode == NET_INTERNET || mode == NET_LOCAL || mode == NET_ENABLED); y++)
            for (int x = 0; x < bars.w; x++)
                if (!CH(PX(s->icon[k], x + 7, y + 1), 3) && CH(PX(bars, x, y), 3))
                    PX(s->icon[k], x + 7, y + 1) = RGBA32(0x90, 0x90, 0x90, CH(PX(bars, x, y), 3) * 62 / 255);
    }
    free(sym.px);
    free(person.px);
    free(dot.px);
    free(pair.px);
    free(bars.px);
    free(waves.px);
    free(off.px);

    // Mode pills, as the layout draws them: P_NetModeBase_00 (white at 200/255) with P_NetMode_00 (the
    // mode's colour, from the NetMode animation; 1 px smaller each side) on it. The texture is the pill's
    // left end; its last column stretches across the middle and the right end mirrors it. The colour
    // varies only +-7% with the texture's brightness, as on a real console. Each kit is both ends and one
    // middle column; drawPill stretches that column to the text's width, as the HOME Menu resizes the pane.
    static const uint32_t pillColor[NET_MODES] = { 0x51BBEDFF, 0x4DD93AFF, 0xE57F32FF, 0xE5E6E6FF, 0x919191FF };
    enum { PW = PILL_KIT };
    Pic cap = layoutTexture(hud, size, "HudNetModeL_00.bclim");
    for (int k = 0; k < NET_MODES && cap.w == 8 && cap.h == 16; k++) {
        Pic pill = picNew(PW, 18);
        uint32_t c = pillColor[k];
        for (int y = 0; y < 18 && pill.px; y++)
            for (int x = 0; x < PW; x++) {
                int bx = x < 8 ? x : x >= PW - 8 ? PW - 1 - x : 7;
                PX(pill, x, y) = RGBA32(255, 255, 255, CH(PX(cap, bx, y * 16 / 18), 3) * 200 / 255);
                if (x < 1 || x > PW - 2 || y < 1 || y > 16) continue;
                int ix = x - 1, cx = ix < 8 ? ix : ix >= PW - 10 ? PW - 3 - ix : 7;
                double f = 0.92 + 0.14 * CH(PX(cap, 7, y - 1), 0) / 255;
                blend(pill, x, y, RGBA32((int)fmin(255, CH(c, 0) * f), (int)fmin(255, CH(c, 1) * f),
                                         (int)fmin(255, CH(c, 2) * f), 255), CH(PX(cap, cx, y - 1), 3));
            }
        s->icon[SB_PILL + k] = pill;  // at (24, 1)
    }
    free(cap.px);

    // Steps and Play Coins: 20x20 from the middle of the mirrored 32x32 texture.
    Pic half = layoutTexture(hud, size, "HudWalk_W_00.bclim"), full = mirror(half, false);
    s->icon[SB_WALK] = crop(full, 6, 6, 26, 26);
    material(s->icon[SB_WALK], 0xFFFFFF00, 0x3C3C3CFF);  // P_Walk_00's material
    free(half.px); free(full.px);
    half = layoutTexture(hud, size, "HudCoin_W_00.bclim"); full = mirror(half, false);
    Pic coin = crop(full, 6, 6, 26, 26);
    free(half.px); free(full.px);
    static const int yellow[3] = { 0xB4, 0xB4, 0x00 }, top[3] = { 255, 255, 255 }, bottom[3] = { 240, 160, 80 };
    for (int y = 0; y < 20 && coin.px; y++)
        for (int x = 0; x < 20; x++) {
            uint32_t v = PX(coin, x, y);
            int c[3];
            for (int k = 0; k < 3; k++) {
                double base = yellow[k] + (255 - yellow[k]) * (int)CH(v, 0) / 255.0;  // material: dark -> yellow
                c[k] = (int)(base * (top[k] + (bottom[k] - top[k]) * y / 19.0) / 255);  // vertex colours
            }
            PX(coin, x, y) = RGBA32(c[0], c[1], c[2], CH(v, 3));
        }
    s->icon[SB_COIN] = coin;

    // Battery, with the colour steps (TEV stages) of the layout's own materials:
    // Frame, P_Bat_00: HudBatBase_01's top half mirrored down; colour 0x32 * l + 0xFF * (1 - l) for the
    //   texture's brightness l (its white ring comes out dark), its alpha as is.
    // Fill, P_BatF_00 (19x10 at 8, 5): the HOME Menu slides the mask HudBatMask_00 (clear on the left,
    //   solid on the right) to light the right part, 23aae6 (f57d41 when low); the rest is 919191 at
    //   half opacity. Every pixel is then 2 x colour x HudBatLgt_01's alpha (its right half for the lit
    //   part, its left half for the rest), or 2 x colour x 0x80 in the gaps between HudBat_02's bars,
    //   which are clear when unlit.
    half = layoutTexture(hud, size, "HudBatBase_01.bclim"); full = mirror(half, true);
    Pic shell = crop(full, 0, 6, 32, 26), cells = layoutTexture(hud, size, "HudBat_02.bclim");
    Pic light = layoutTexture(hud, size, "HudBatLgt_01.bclim");
    free(half.px); free(full.px);
    for (int i = 0; shell.px && i < shell.w * shell.h; i++) {
        int l = CH(shell.px[i], 0), c = (0x32 * l + 0xFF * (255 - l) + 127) / 255;
        shell.px[i] = RGBA32(c, c, c, CH(shell.px[i], 3));
    }
    static const int lit[4] = { 5, 10, 14, 19 };  // round(19 * n / 4), lit from the right
    for (int k = 0; k < 5 && shell.px && cells.w >= 16 && cells.h >= 8 && light.w >= 8 && light.h >= 8; k++) {
        Pic bat = crop(shell, 0, 0, 32, 20);
        uint32_t on = k == 0 ? RGBA32(0xF5, 0x7D, 0x41, 255) : k == 4 ? RGBA32(0xE8, 0x46, 0x3C, 255) : RGBA32(0x23, 0xAA, 0xE6, 255);
        for (int y = 0; y < 10 && bat.px; y++) {
            int row = (int)floor((-0.125 + 1.25 * (y + 0.5) / 10) * 8);  // P_BatF_00's second texture coordinates
            row = row < 0 ? 0 : row > 7 ? 7 : row;
            for (int x = 0; x < 19; x++) {
                bool isLit = x >= 19 - lit[k % 4], bar = CH(PX(cells, x % 16, y * 8 / 10), 3);
                if (!isLit && !bar) continue;  // clear: the frame's white shows
                uint32_t col = isLit ? on : RGBA32(0x91, 0x91, 0x91, 255);
                int g = bar ? CH(PX(light, isLit ? 7 : 0, row), 3) : 0x80, c[3];
                for (int i = 0; i < 3; i++) { c[i] = 2 * CH(col, i) * g / 255; if (c[i] > 255) c[i] = 255; }
                blend(bat, 8 + x, 5 + y, RGBA32(c[0], c[1], c[2], 255), isLit ? 255 : 128);
            }
        }
        s->icon[k < 4 ? SB_BATTERY0 + k : SB_BATRED] = bat;  // at (368, 0)
    }
    // Charging, frames 4-6. Glow, P_BatF_01: f57d41, 2 x colour x HudBatLgt_01's alpha (its right edge).
    // Plug, P_BatF_03 over P_BatF_02 (323232): ff732e (charging) or 23afe6 (charged), a quarter of the way
    // to 919191 (measured on a console screenshot: d87944 away from the plug's edges),
    // at 2 x the alpha of HudBatPlg_01: clear in the plug's shape. The pane's texture coordinates
    // (u 0-1.19, v 0.375-1.625, mirrored past 1) give one texel per pixel: rows 3-7 then 7-3, and
    // columns past 15 repeat the last one (the cord).
    Pic plug = layoutTexture(hud, size, "HudBatPlg_01.bclim");
    for (int k = 0; k < 3 && shell.px && light.h >= 8 && plug.w == 16 && plug.h == 8; k++) {
        Pic bat = crop(shell, 0, 0, 32, 20);
        uint32_t c = k == 1 ? 0xFF732EFF : 0x23AFE6FF;
        for (int y = 0; y < 10 && bat.px; y++)
            for (int x = 0; x < 19; x++) {
                int row = (int)floor((-0.125 + 1.25 * (y + 0.5) / 10) * 8), v = y < 5 ? 3 + y : 12 - y, o[3];
                row = row < 0 ? 0 : row > 7 ? 7 : row;
                int a = 2 * CH(PX(plug, x < 15 ? x : 15, v), 3);
                if (a > 255) a = 255;
                for (int i = 0; i < 3; i++) {
                    o[i] = k == 0 ? 2 * CH(0xF57D41FF, i) * CH(PX(light, 7, row), 3) / 255
                                  : (0x32 * (255 - a) + (3 * CH(c, i) + 0x91) / 4 * a) / 255;
                    if (o[i] > 255) o[i] = 255;
                }
                blend(bat, 8 + x, 5 + y, RGBA32(o[0], o[1], o[2], 255), 255);
            }
        s->icon[SB_BATGLOW + k] = bat;
    }
    free(plug.px);
    free(shell.px);
    free(cells.px);
    free(light.px);
}

// The glyph the font gives character c: the first CMAP block that covers c decides, as on the 3DS.
// -1 if none.
static int glyphFor(const uint8_t *f, size_t size, int c)
{
    for (const uint8_t *m = memmem(f, size, "CMAP", 4); m && m + 22 <= f + size;
         m = memmem(m + 4, size - (m + 4 - f), "CMAP", 4)) {
        int lo = rd16(m + 8), hi = rd16(m + 10), method = rd16(m + 12);
        if (method == 2) {
            int n = rd16(m + 20);
            for (int k = 0; k < n && m + 26 + 4 * k <= f + size; k++)
                if (rd16(m + 22 + 4 * k) == c) return rd16(m + 24 + 4 * k);
        } else if (c >= lo && c <= hi) {
            return method == 0 ? rd16(m + 20) + c - lo : rd16(m + 20 + 2 * (c - lo));
        }
    }
    return -1;
}

// Every character of the status bar font: the glyph's cell, its left offset and advance.
static void buildGlyphs(StatusSprites *s, const uint8_t *f, size_t size)
{
    const uint8_t *t = memmem(f, size, "TGLP", 4), *w = memmem(f, size, "CWDH", 4);
    if (!t || !w || t + 0x20 > f + size || w + 16 > f + size) return;
    int cw = t[8], ch = t[9], fmt = rd16(t + 0x12), cols = rd16(t + 0x14), rows = rd16(t + 0x16);
    int sw = rd16(t + 0x18), sh = rd16(t + 0x1A), sheets = rd16(t + 0x10);
    uint32_t sheetSize = rd32(t + 0xC), data = rd32(t + 0x1C);
    int first = rd16(w + 8), last = rd16(w + 10);
    // Every character any CMAP block names, each once.
    for (const uint8_t *m = memmem(f, size, "CMAP", 4); m && m + 22 <= f + size;
         m = memmem(m + 4, size - (m + 4 - f), "CMAP", 4)) {
        int lo = rd16(m + 8), hi = rd16(m + 10), method = rd16(m + 12), n = method == 2 ? rd16(m + 20) : hi - lo + 1;
        for (int k = 0; k < n && s->glyphs < SB_GLYPHS; k++) {
            if (method == 2 && m + 26 + 4 * k > f + size) break;
            int c = method == 2 ? rd16(m + 22 + 4 * k) : lo + k, seen = 0;
            for (int j = 0; j < s->glyphs && !seen; j++) seen = s->glyph[j].code == c;
            int g = glyphFor(f, size, c);
            if (seen || g < first || g > last || w + 16 + 3 * (g - first) + 3 > f + size) continue;
            const uint8_t *e = w + 16 + 3 * (g - first);
            int page = g / (cols * rows), cell = g % (cols * rows);
            int x0 = cell % cols * (cw + 1) + 1, y0 = cell / cols * (ch + 1) + 1;  // 1 px between cells
            if (page >= sheets || data + (size_t)(page + 1) * sheetSize > size) continue;
            Pic p = picNew(cw, ch);
            for (int y = 0; y < ch && p.px; y++)
                for (int x = 0; x < cw; x++) {
                    int l, a;
                    if (x0 + x < sw && y0 + y < sh &&
                        texel(f + data + (size_t)page * sheetSize, sheetSize, sw, fmt, x0 + x, y0 + y, &l, &a))
                        PX(p, x, y) = RGBA32(l, l, l, a);
                }
            material(p, 0xFFFFFF00, 0x323232FF);  // the status bar texts' material (T_Date_00 and the others)
            s->glyph[s->glyphs++] = (HudGlyph){ c, p, (int8_t)e[0], e[2] };
        }
    }
}

// The glyph for character c, or NULL if the font has none.
static const HudGlyph *statusGlyph(const StatusSprites *s, int c)
{
    for (int k = 0; k < s->glyphs; k++)
        if (s->glyph[k].code == c && s->glyph[k].pic.px) return &s->glyph[k];
    return NULL;
}

// False if a picture is missing: the files are not what this app was made for.
static bool statusSpritesBuild(StatusSprites *s, const uint8_t *hud, size_t hudSize, const uint8_t *font, size_t fontSize)
{
    memset(s, 0, sizeof *s);
    buildIcons(s, hud, hudSize);
    buildGlyphs(s, font, fontSize);
    for (int k = 0; k < SB_ICONS; k++)
        if (!s->icon[k].px) return false;
    return statusGlyph(s, '0') != NULL;
}

static void statusSpritesFree(StatusSprites *s)
{
    for (int k = 0; k < SB_ICONS; k++) free(s->icon[k].px);
    for (int k = 0; k < s->glyphs; k++) free(s->glyph[k].pic.px);
}
