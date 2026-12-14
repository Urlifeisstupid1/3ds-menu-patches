// Menu Tweaks: pick HOME Menu tweaks, then build and install the matching Luma patch files.
#include <3ds.h>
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
    [OPT_ICON]     = "Each bar of the battery icon is 25%.",
    [OPT_CLOCK]    = "am/pm needs a Date setting other than Default.",
    [OPT_ZERO]     = "Leading zero on the hour: 09:07 or 9:07.",
    [OPT_DATE]     = "How much of the date to show.",
    [OPT_WALKCOIN] = "Which counter the status bar shows.",
    [OPT_SPEED]    = "How often steps and coins swap.",
};

static PrintConsole top, bottom;

// Bottom screen: 40x30 characters of 8x8 px. Each option is a 3-line row; buttons below them.
#define ROW_Y(i)    (2 + 3 * (i))  // text line of option i
#define VALUE_X     20             // "<" column; ">" is at column 38
#define BUTTON_Y    25

// What the status bar will look like (English, at 21:07), so changes can be seen before saving.
static void preview(char *out, size_t size)
{
    const char *date[] = { "14/12 (Mon)", "14/12", "Mon", "" };
    const char *hour = values[OPT_CLOCK] == 0 ? "21" : values[OPT_ZERO] == 2 ? "9" : "09";
    snprintf(out, size, "%s %s:07%s%s", date[values[OPT_DATE]], hour,
             values[OPT_CLOCK] == 2 ? "pm" : "", values[OPT_PERCENT] ? "  82%" : "");
}

static void draw(int cursor, const char *status)
{
    char bar[48];
    preview(bar, sizeof bar);
    consoleSelect(&top);
    consoleClear();
    printf("\x1b[1;1H\x1b[46;30m%-50s\x1b[0m", " Menu Tweaks  -  EU HOME Menu 11.17");
    printf("\x1b[4;3HStatus bar preview:");
    printf("\x1b[6;3H\x1b[47;30m %-44s \x1b[0m", bar);
    printf("\x1b[10;3H\x1b[36m%s\x1b[0m", options[cursor].name);
    printf("\x1b[11;3H%s", help[cursor]);
    printf("\x1b[15;3H%s", status);
    printf("\x1b[24;3HTouch < > or use the D-Pad and A");
    printf("\x1b[25;3HX  save and restart the 3DS");
    printf("\x1b[26;3HSTART  quit without saving");
    printf("\x1b[28;3H\x1b[90mNeeds Luma 'Enable game patching'.\x1b[0m");

    consoleSelect(&bottom);
    consoleClear();
    for (int i = 0; i < NUM_OPTIONS; i++) {
        const char *bg = i == cursor ? "\x1b[44m" : "";
        for (int line = -1; line <= 1; line++)  // highlight the whole row
            printf("\x1b[%d;1H%s%40s\x1b[0m", ROW_Y(i) + line + 1, bg, "");
        printf("\x1b[%d;2H%s%s", ROW_Y(i) + 1, bg, options[i].name);
        printf("\x1b[%d;%dH%s\x1b[33m<\x1b[37m %s%-15s\x1b[37m \x1b[33m>\x1b[0m", ROW_Y(i) + 1, VALUE_X + 1, bg,
               values[i] ? "\x1b[32m" : "", options[i].choices[values[i]]);
    }
    for (int line = 0; line < 3; line++)
        printf("\x1b[%d;2H\x1b[42;30m%24s\x1b[0m \x1b[41;37m%13s\x1b[0m", BUTTON_Y + line + 1, "", "");
    printf("\x1b[%d;6H\x1b[42;30mSave & restart (X)\x1b[0m", BUTTON_Y + 2);
    printf("\x1b[%d;30H\x1b[41;37mQuit\x1b[0m", BUTTON_Y + 2);
}

static void change(int i, int step)
{
    values[i] = (values[i] + step + options[i].count) % options[i].count;
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, &top);
    consoleInit(GFX_BOTTOM, &bottom);
    romfsInit();
    cfguInit();

    u8 region = 0xFF;
    CFGU_SecureInfoGetRegion(&region);
    bool supported = region == CFG_REGION_EUR;

    loadConfig();
    int cursor = 0;
    const char *status = supported ? "" : "\x1b[31mOnly European consoles are supported.\x1b[0m";
    draw(cursor, status);

    while (aptMainLoop()) {
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & KEY_START) break;
        if (!supported) { gspWaitForVBlank(); continue; }

        bool save = k & KEY_X, quit = false;
        if (k & KEY_TOUCH) {
            touchPosition t;
            hidTouchRead(&t);
            int col = t.px / 8, line = t.py / 8;
            int row = (line - ROW_Y(0) + 1) / 3;
            if (line >= ROW_Y(0) - 1 && row < NUM_OPTIONS) {
                cursor = row;
                if (col >= VALUE_X - 1) {  // left half of the value goes back, right half forward
                    change(row, col < VALUE_X + 10 ? -1 : 1);
                    status = "Not saved yet.";
                }
            } else if (line >= BUTTON_Y && line < BUTTON_Y + 3) {
                save = col >= 1 && col < 25;
                quit = col >= 26;
            }
        }
        if (quit) break;
        if (k & KEY_DOWN) cursor = (cursor + 1) % NUM_OPTIONS;
        if (k & KEY_UP) cursor = (cursor + NUM_OPTIONS - 1) % NUM_OPTIONS;
        int step = (k & (KEY_RIGHT | KEY_A)) ? 1 : (k & KEY_LEFT) ? -1 : 0;
        if (step) {
            change(cursor, step);
            status = "Not saved yet.";
        }
        if (save && values[OPT_CLOCK] == 2 && values[OPT_DATE] == 0) {
            // "29pm 100%" pushes the clock 20 px left, into a full-length date.
            status = "\x1b[31mam/pm needs a shorter Date setting.\x1b[0m";
        } else if (save) {
            draw(cursor, "Saving...");
            if (!install()) {
                status = "\x1b[31mFailed writing to the SD card.\x1b[0m";
            } else if (R_SUCCEEDED(ptmSysmInit())) {
                // Changes apply once the HOME Menu reloads. ptm:sysm reboots right away (Luma allows it).
                draw(cursor, "\x1b[32mSaved. Restarting...\x1b[0m");
                PTMSYSM_RebootAsync(0);
                ptmSysmExit();
                while (aptMainLoop()) gspWaitForVBlank();
                break;
            } else {
                status = "\x1b[32mSaved.\x1b[0m Restart the 3DS to apply.";
            }
        }
        if (k) draw(cursor, status);
        gspWaitForVBlank();
    }

    cfguExit();
    romfsExit();
    gfxExit();
    return 0;
}
