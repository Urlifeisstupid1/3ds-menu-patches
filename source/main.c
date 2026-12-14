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

static void draw(int cursor, const char *status)
{
    consoleClear();
    printf("\x1b[1;1H\x1b[36mMenu Tweaks\x1b[0m  (EU HOME Menu 11.17)\n\n");
    for (int i = 0; i < NUM_OPTIONS; i++) {
        bool on = values[i] != 0;
        printf(" %s %-17s %s%s\x1b[0m\n", i == cursor ? ">" : " ", options[i].name,
               on ? "\x1b[32m" : "", options[i].choices[values[i]]);
    }
    printf("\n UP/DOWN select  LEFT/RIGHT or A change\n X save & install\n START exit (restarts the 3DS if saved)\n\n");
    printf(" Needs Luma 'Enable game patching'.\n\n");
    printf(" %s\n", status);
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    romfsInit();
    cfguInit();

    u8 region = 0xFF;
    CFGU_SecureInfoGetRegion(&region);
    bool supported = region == CFG_REGION_EUR;

    loadConfig();
    int cursor = 0;
    bool saved = false;
    const char *status = supported ? "" : "\x1b[31mOnly European consoles are supported.\x1b[0m";
    draw(cursor, status);

    while (aptMainLoop()) {
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & KEY_START) {
            // Changes only apply once the HOME Menu reloads, so restart if anything was saved.
            // ptm:sysm reboots right away (Luma allows it); APT's reset only happens once the app closes.
            if (saved && R_SUCCEEDED(ptmSysmInit())) {
                draw(cursor, "Restarting...");
                PTMSYSM_RebootAsync(0);
                ptmSysmExit();
                while (aptMainLoop()) gspWaitForVBlank();
            }
            break;
        }
        if (!supported) { gspWaitForVBlank(); continue; }

        if (k & KEY_DOWN) cursor = (cursor + 1) % NUM_OPTIONS;
        if (k & KEY_UP) cursor = (cursor + NUM_OPTIONS - 1) % NUM_OPTIONS;
        int step = (k & (KEY_RIGHT | KEY_A)) ? 1 : (k & KEY_LEFT) ? -1 : 0;
        if (step) {
            values[cursor] = (values[cursor] + step + options[cursor].count) % options[cursor].count;
            status = "Not saved yet.";
        }
        if ((k & KEY_X) && values[OPT_CLOCK] == 2 && values[OPT_DATE] == 0) {
            // "29pm 100%" pushes the clock 20 px left, into a full-length date.
            status = "\x1b[31mam/pm needs a shorter Date setting.\x1b[0m";
        } else if (k & KEY_X) {
            saved = install();
            status = saved ? "\x1b[32mSaved. Press START to restart and apply.\x1b[0m"
                           : "\x1b[31mFailed writing to the SD card.\x1b[0m";
        }
        if (k) draw(cursor, status);
        gspWaitForVBlank();
    }

    cfguExit();
    romfsExit();
    gfxExit();
    return 0;
}
