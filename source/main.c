// Menu Tweaks: pick Home Menu tweaks, then install the matching prebuilt Luma patch.
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define TITLE_DIR "sdmc:/luma/titles/0004003000009802"
#define CFG_PATH  "sdmc:/3ds/menu-tweaks.cfg"

static const char *names[] = { "Battery % in status bar", "Battery icon: 25% per bar", "12-hour clock" };
#define NUM_TWEAKS 3
#define PERCENT 1

static bool copyFile(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[4096];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static int loadMask(void)
{
    int mask = 0;
    FILE *f = fopen(CFG_PATH, "r");
    if (f) {
        if (fscanf(f, "%d", &mask) != 1 || mask < 0 || mask > 7) mask = 0;
        fclose(f);
    }
    return mask;
}

static bool install(int mask)
{
    // Only our own files are removed; anything else in the folder is left alone.
    remove(TITLE_DIR "/code.ips");
    remove(TITLE_DIR "/exheader.bin");
    remove(TITLE_DIR "/romfs/font/Hud_JP.bcfnt");
    remove(TITLE_DIR "/romfs/hud_LZ.bin");

    bool ok = true;
    if (mask) {
        mkdir("sdmc:/luma", 0777);
        mkdir("sdmc:/luma/titles", 0777);
        mkdir(TITLE_DIR, 0777);
        char src[64];
        snprintf(src, sizeof src, "romfs:/patches/%d/code.ips", mask);
        ok &= copyFile(src, TITLE_DIR "/code.ips");
        snprintf(src, sizeof src, "romfs:/patches/%d/exheader.bin", mask);
        ok &= copyFile(src, TITLE_DIR "/exheader.bin");
        if (mask & PERCENT) {
            mkdir(TITLE_DIR "/romfs", 0777);
            mkdir(TITLE_DIR "/romfs/font", 0777);
            ok &= copyFile("romfs:/patches/romfs/font/Hud_JP.bcfnt", TITLE_DIR "/romfs/font/Hud_JP.bcfnt");
            ok &= copyFile("romfs:/patches/romfs/hud_LZ.bin", TITLE_DIR "/romfs/hud_LZ.bin");
        }
    }

    mkdir("sdmc:/3ds", 0777);
    FILE *f = fopen(CFG_PATH, "w");
    if (f) { fprintf(f, "%d\n", mask); fclose(f); } else ok = false;
    return ok;
}

static void draw(int mask, int cursor, const char *status)
{
    consoleClear();
    printf("\x1b[1;1H\x1b[36mMenu Tweaks\x1b[0m  (EU Home Menu 11.17)\n\n");
    for (int i = 0; i < NUM_TWEAKS; i++)
        printf(" %s [%s] %s\n", i == cursor ? ">" : " ", (mask >> i) & 1 ? "\x1b[32mON \x1b[0m" : "OFF", names[i]);
    printf("\n UP/DOWN select   A toggle\n X save & install\n START exit (restarts the 3DS if saved)\n\n");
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

    int mask = loadMask(), cursor = 0;
    bool saved = false;
    const char *status = supported ? "" : "\x1b[31mOnly European consoles are supported.\x1b[0m";
    draw(mask, cursor, status);

    while (aptMainLoop()) {
        hidScanInput();
        u32 k = hidKeysDown();
        if (k & KEY_START) {
            // Changes only apply once the HOME Menu reloads, so restart if anything was saved.
            if (saved && R_SUCCEEDED(APT_HardwareResetAsync())) {
                draw(mask, cursor, "Restarting...");
                while (aptMainLoop()) gspWaitForVBlank();  // the system closes the app
            }
            break;
        }
        if (!supported) { gspWaitForVBlank(); continue; }

        if (k & KEY_DOWN) cursor = (cursor + 1) % NUM_TWEAKS;
        if (k & KEY_UP) cursor = (cursor + NUM_TWEAKS - 1) % NUM_TWEAKS;
        if (k & KEY_A) { mask ^= 1 << cursor; status = "Not saved yet."; }
        if (k & KEY_X) {
            saved = install(mask);
            status = saved ? "\x1b[32mSaved. Press START to restart and apply.\x1b[0m"
                           : "\x1b[31mFailed writing to the SD card.\x1b[0m";
        }
        if (k) draw(mask, cursor, status);
        gspWaitForVBlank();
    }

    cfguExit();
    romfsExit();
    gfxExit();
    return 0;
}
