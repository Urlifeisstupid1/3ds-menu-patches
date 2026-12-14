// Menu Tweaks: pick HOME Menu tweaks, then build and install the matching Luma patch files.
#include <3ds.h>
#include <citro2d.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "hudfile.h"

#define TITLE_DIR "sdmc:/luma/titles/0004003000009802"
#define ROMFS_DIR TITLE_DIR "/romfs"
#define CFG_PATH  "sdmc:/3ds/menu-tweaks.cfg"

typedef struct {
    const char *name;
    int count;
    const char *choices[5];
} Option;

enum { OPT_PERCENT, OPT_ICON, OPT_CLOCK, OPT_ZERO, OPT_DATE, OPT_WALKCOIN, OPT_SPEED, NUM_OPTIONS };

static const Option options[NUM_OPTIONS] = {
    [OPT_PERCENT]  = { "Battery %",        2, { "Off", "On" } },
    [OPT_ICON]     = { "Battery icon",     2, { "Normal", "25% per bar" } },
    [OPT_CLOCK]    = { "Clock",            3, { "24-hour", "12-hour", "12-hour am/pm" } },
    [OPT_ZERO]     = { "Hour zero",        3, { "Default", "Always (09)", "Never (9)" } },
    [OPT_DATE]     = { "Date",             4, { "Default", "No weekday", "Weekday only", "Hidden" } },
    [OPT_WALKCOIN] = { "Steps/coins",      4, { "Alternate", "Steps only", "Coins only", "Hidden" } },
    [OPT_SPEED]    = { "Steps/coins swap", 3, { "Every 6s", "Every 12s", "Every 24s" } },
};

static int values[NUM_OPTIONS];

static void loadConfig(void)
{
    FILE *f = fopen(CFG_PATH, "r");
    if (!f) return;
    char line[128] = "";
    if (fgets(line, sizeof line, f)) {
        int v[NUM_OPTIONS], n = sscanf(line, "v2 %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
        int mask;
        if (n == NUM_OPTIONS) {
            for (int i = 0; i < NUM_OPTIONS; i++)
                values[i] = v[i] >= 0 && v[i] < options[i].count ? v[i] : 0;
        } else if (sscanf(line, "%d", &mask) == 1) {  // v0.1: bit 1 = battery %, 2 = icon, 4 = 12-hour
            values[OPT_PERCENT] = mask & 1; values[OPT_ICON] = !!(mask & 2); values[OPT_CLOCK] = !!(mask & 4);
        }
    }
    fclose(f);
}

static bool saveConfig(void)
{
    mkdir("sdmc:/3ds", 0777);
    FILE *f = fopen(CFG_PATH, "w");
    if (!f) return false;
    fprintf(f, "v2");
    for (int i = 0; i < NUM_OPTIONS; i++) fprintf(f, " %d", values[i]);
    fprintf(f, "\n");
    return fclose(f) == 0;
}

static bool copyFile(const char *src, const char *dst)
{
    size_t size;
    uint8_t *data = readFile(src, &size);
    if (!data) return false;
    FILE *out = fopen(dst, "wb");
    bool ok = out && fwrite(data, 1, size, out) == size;
    if (out && fclose(out) != 0) ok = false;
    free(data);
    return ok;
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
    remove(TITLE_DIR "/code.ips");
    remove(TITLE_DIR "/exheader.bin");
    const char *parts[3];
    int n = 0;
    if (values[OPT_PERCENT]) parts[n++] = "romfs:/code/percent.ips";
    if (values[OPT_ICON])    parts[n++] = "romfs:/code/icon.ips";
    if (values[OPT_CLOCK])   parts[n++] = "romfs:/code/hour12.ips";
    if (!n) return true;

    FILE *f = fopen(TITLE_DIR "/code.ips", "wb");
    if (!f) return false;
    bool ok = fwrite("PATCH", 1, 5, f) == 5;
    for (int i = 0; i < n; i++) ok = ok && appendFile(f, parts[i]);
    ok = ok && fwrite("EOF", 1, 3, f) == 3;
    if (fclose(f) != 0) ok = false;
    return ok && copyFile("romfs:/exheader.bin", TITLE_DIR "/exheader.bin");
}

static bool installHud(void)
{
    size_t size, patSize;
    uint8_t *hud = readFile("romfs:/hud.bin", &size);
    if (!hud) return false;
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
    ok = ok && writeLz11Literal(ROMFS_DIR "/hud_LZ.bin", hud, size);
    free(hud);
    return ok;
}

// Writes or removes the status bar texts for every language the app has files for.
static bool installMessages(bool install)
{
    DIR *d = opendir("romfs:/msbt");
    if (!d) return false;
    bool ok = true;
    struct dirent *e;
    char src[320], dst[320];
    if (install) mkdir(ROMFS_DIR "/message_hud", 0777);
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(dst, sizeof dst, ROMFS_DIR "/message_hud/%s", e->d_name);
        if (!install) {
            snprintf(dst + strlen(dst), sizeof dst - strlen(dst), "/hud_msbt_LZ.bin");
            remove(dst);
            continue;
        }
        mkdir(dst, 0777);
        snprintf(dst + strlen(dst), sizeof dst - strlen(dst), "/hud_msbt_LZ.bin");
        snprintf(src, sizeof src, "romfs:/msbt/%s/d%dz%da%d.bin", e->d_name, values[OPT_DATE], values[OPT_ZERO],
                 values[OPT_CLOCK] == 2);
        ok &= copyFile(src, dst);
    }
    closedir(d);
    return ok;
}

static bool install(void)
{
    mkdir("sdmc:/luma", 0777);
    mkdir("sdmc:/luma/titles", 0777);
    mkdir(TITLE_DIR, 0777);
    bool ok = installCode();

    // Only our own files are removed; anything else in the folder is left alone.
    remove(ROMFS_DIR "/hud_LZ.bin");
    remove(ROMFS_DIR "/font/Hud_JP.bcfnt");
    bool romfs = values[OPT_PERCENT] || values[OPT_CLOCK] == 2 || values[OPT_ZERO] || values[OPT_DATE] || values[OPT_WALKCOIN] || values[OPT_SPEED];
    if (romfs) {
        mkdir(ROMFS_DIR, 0777);
        mkdir(ROMFS_DIR "/font", 0777);
        ok &= copyFile("romfs:/font.bcfnt", ROMFS_DIR "/font/Hud_JP.bcfnt");
        ok &= installHud();
    }
    ok &= installMessages(romfs);
    return saveConfig() && ok;
}

static const char *help[NUM_OPTIONS] = {
    [OPT_PERCENT]  = "Shows the battery level next to the clock.",
    [OPT_ICON]     = "Each bar of the battery icon stands for 25%.",
    [OPT_CLOCK]    = "am/pm needs a Date setting other than Default, to make room.",
    [OPT_ZERO]     = "Leading zero on the hour: 09:07 or 9:07.",
    [OPT_DATE]     = "How much of the date to show.",
    [OPT_WALKCOIN] = "Which counter the status bar shows: steps, Play Coins or both.",
    [OPT_SPEED]    = "How often steps and Play Coins take turns.",
};

// --- drawing (citro2d), in the style of the console's system software ---------------------------

#define RGB(r, g, b) C2D_Color32(r, g, b, 255)
#define C_BG      RGB(250, 245, 214)
#define C_PANEL   RGB(234, 227, 190)
#define C_BUTTON  RGB(255, 255, 250)
#define C_EDGE    RGB(196, 190, 168)
#define C_SHADOW  RGB(214, 208, 180)
#define C_TEXT    RGB(72, 72, 72)
#define C_DIM     RGB(140, 136, 120)
#define C_SELECT  RGB(76, 214, 112)
#define C_PILL    RGB(88, 152, 196)
#define C_ON      RGB(52, 160, 84)
#define C_BAR     RGB(110, 110, 110)
#define C_TAB     RGB(84, 84, 84)
#define C_WHITE   RGB(255, 255, 255)
#define C_ERROR   RGB(206, 64, 64)

static C2D_TextBuf textBuf;

static void rrect(float x, float y, float w, float h, float r, u32 c)
{
    C2D_DrawRectSolid(x + r, y, 0, w - 2 * r, h, c);
    C2D_DrawRectSolid(x, y + r, 0, w, h - 2 * r, c);
    C2D_DrawCircleSolid(x + r, y + r, 0, r, c);
    C2D_DrawCircleSolid(x + w - r, y + r, 0, r, c);
    C2D_DrawCircleSolid(x + r, y + h - r, 0, r, c);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0, r, c);
}

// A raised button: shadow, edge, face; a green ring when selected.
static void button(float x, float y, float w, float h, bool selected)
{
    rrect(x, y + 2, w, h, 6, C_SHADOW);
    if (selected) rrect(x - 2, y - 2, w + 4, h + 4, 8, C_SELECT);
    rrect(x, y, w, h, 6, C_EDGE);
    rrect(x + 1, y + 1, w - 2, h - 2, 5, C_BUTTON);
}

// flags: 0 (left), C2D_AlignCenter (x is the centre) or C2D_AlignRight (x is the right edge).
static void text(float x, float y, float scale, u32 color, u32 flags, const char *str)
{
    C2D_Text t;
    C2D_TextParse(&t, textBuf, str);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, scale, scale, color);
}

static void dots(float x0, float x1, float y)
{
    for (float x = x0; x < x1; x += 6) C2D_DrawRectSolid(x, y, 0, 2, 2, C_EDGE);
}

// Bottom screen layout, shared by drawing and touch.
#define ROW_X 12
#define ROW_W 296
#define ROW_H 24
#define ROW_Y(i) (8 + 27 * (i))
#define VAL_X 166  // value pill: VAL_X..VAL_X+VAL_W; the left half goes back, the right half forward
#define VAL_W 136
#define BAR_Y 208

// What the status bar will look like (English, at 21:07), so changes can be seen before saving.
static void preview(char *out, size_t size)
{
    const char *date[] = { "14/12 (Mon)", "14/12", "Mon", "" };
    const char *hour = values[OPT_CLOCK] == 0 ? "21" : values[OPT_ZERO] == 2 ? "9" : "09";
    snprintf(out, size, "%s  %s:07%s%s", date[values[OPT_DATE]], hour,
             values[OPT_CLOCK] == 2 ? "pm" : "", values[OPT_PERCENT] ? "  82%" : "");
}

static void draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom, int cursor, const char *status, u32 statusColor)
{
    char bar[48];
    preview(bar, sizeof bar);
    C2D_TextBufClear(textBuf);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    C2D_TargetClear(top, C_BG);
    C2D_SceneBegin(top);
    text(200, 10, 0.9f, C_TEXT, C2D_AlignCenter, "Menu Tweaks");
    text(200, 38, 0.5f, C_DIM, C2D_AlignCenter, "HOME Menu status bar  -  Europe, 11.17");
    dots(24, 378, 62);
    rrect(20, 74, 360, 60, 8, C_PANEL);
    text(36, 80, 0.5f, C_DIM, 0, "Status bar preview");
    rrect(36, 100, 328, 24, 4, RGB(150, 150, 150));
    text(357, 103, 0.6f, RGB(40, 40, 40), C2D_AlignRight, bar);  // shadow, like the real bar's outline
    text(356, 102, 0.6f, C_WHITE, C2D_AlignRight, bar);
    rrect(20, 142, 360, 66, 8, C_PANEL);
    rrect(32, 150, 118, 20, 5, C_PILL);
    text(91, 152, 0.5f, C_WHITE, C2D_AlignCenter, options[cursor].name);
    C2D_Text t;
    C2D_TextParse(&t, textBuf, help[cursor]);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, 34, 176, 0, 0.5f, 0.5f, C_TEXT, 336.0f);
    text(380, 216, 0.55f, statusColor, C2D_AlignRight, status);

    C2D_TargetClear(bottom, C_BG);
    C2D_SceneBegin(bottom);
    for (int i = 0; i < NUM_OPTIONS; i++) {
        float y = ROW_Y(i);
        button(ROW_X, y, ROW_W, ROW_H, i == cursor);
        text(ROW_X + 10, y + 4, 0.55f, C_TEXT, 0, options[i].name);
        rrect(VAL_X, y + 3, VAL_W, ROW_H - 6, 5, values[i] ? C_ON : C_PILL);
        text(VAL_X + 8, y + 4, 0.55f, C_WHITE, 0, "<");
        text(VAL_X + VAL_W - 8, y + 4, 0.55f, C_WHITE, C2D_AlignRight, ">");
        text(VAL_X + VAL_W / 2, y + 5, 0.5f, C_WHITE, C2D_AlignCenter, options[i].choices[values[i]]);
    }
    C2D_DrawRectSolid(0, BAR_Y + 6, 0, 320, 240 - BAR_Y - 6, C_BAR);
    rrect(0, BAR_Y, 130, 40, 10, C_TAB);
    rrect(140, BAR_Y, 180, 40, 10, C_TAB);
    rrect(14, BAR_Y + 9, 40, 14, 4, C_WHITE);
    text(34, BAR_Y + 9, 0.4f, C_TAB, C2D_AlignCenter, "START");
    text(62, BAR_Y + 6, 0.65f, C_WHITE, 0, "Quit");
    C2D_DrawCircleSolid(162, BAR_Y + 16, 0, 8, C_WHITE);
    text(162, BAR_Y + 9, 0.45f, C_TAB, C2D_AlignCenter, "X");
    text(176, BAR_Y + 6, 0.65f, C_WHITE, 0, "Save & restart");

    C3D_FrameEnd(0);
}

static void change(int i, int step)
{
    values[i] = (values[i] + step + options[i].count) % options[i].count;
}

int main(void)
{
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    textBuf = C2D_TextBufNew(1024);
    romfsInit();
    cfguInit();

    u8 region = 0xFF;
    CFGU_SecureInfoGetRegion(&region);
    bool supported = region == CFG_REGION_EUR;

    loadConfig();
    int cursor = 0;
    const char *status = supported ? "" : "Only European consoles are supported.";
    u32 statusColor = supported ? C_DIM : C_ERROR;

    while (aptMainLoop()) {
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & KEY_START) break;

        bool save = k & KEY_X, quit = false;
        if (k & KEY_TOUCH) {
            touchPosition t;
            hidTouchRead(&t);
            int row = (t.py - ROW_Y(0) + 2) / 27;
            if (t.py >= BAR_Y) {
                quit = t.px < 135;
                save = !quit;
            } else if (t.py >= ROW_Y(0) - 2 && row < NUM_OPTIONS) {
                cursor = row;
                if (t.px >= VAL_X - 4 && supported) {
                    change(row, t.px < VAL_X + VAL_W / 2 ? -1 : 1);
                    status = "Not saved yet."; statusColor = C_DIM;
                }
            }
        }
        if (quit) break;
        if (k & KEY_DOWN) cursor = (cursor + 1) % NUM_OPTIONS;
        if (k & KEY_UP) cursor = (cursor + NUM_OPTIONS - 1) % NUM_OPTIONS;
        int step = (k & (KEY_RIGHT | KEY_A)) ? 1 : (k & KEY_LEFT) ? -1 : 0;
        if (step && supported) {
            change(cursor, step);
            status = "Not saved yet."; statusColor = C_DIM;
        }
        if (save && !supported) {
            // nothing to do: the status already says why
        } else if (save && values[OPT_CLOCK] == 2 && values[OPT_DATE] == 0) {
            // "29pm 100%" pushes the clock 20 px left, into a full-length date.
            status = "am/pm needs a shorter Date setting."; statusColor = C_ERROR;
        } else if (save) {
            draw(top, bottom, cursor, "Saving...", C_DIM);
            if (!install()) {
                status = "Failed writing to the SD card."; statusColor = C_ERROR;
            } else if (R_SUCCEEDED(ptmSysmInit())) {
                // Changes apply once the HOME Menu reloads. ptm:sysm reboots right away (Luma allows it).
                draw(top, bottom, cursor, "Saved. Restarting...", C_ON);
                PTMSYSM_RebootAsync(0);
                ptmSysmExit();
                while (aptMainLoop()) gspWaitForVBlank();
                break;
            } else {
                status = "Saved. Restart the 3DS to apply."; statusColor = C_ON;
            }
        }
        draw(top, bottom, cursor, status, statusColor);
    }

    C2D_TextBufDelete(textBuf);
    C2D_Fini();
    C3D_Fini();
    cfguExit();
    romfsExit();
    gfxExit();
    return 0;
}
