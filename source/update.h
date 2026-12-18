// Updates: the latest GitHub release of this app, checked in the background at start and installed on
// request (a CIA through AM, or a 3dsx over this one). curl with mbedTLS and Mozilla's root certificates
// (romfs:/cacert.pem), as the system's own HTTPS can't connect to GitHub any more.
#pragma once
#include <3ds.h>
#include <ctype.h>
#include <curl/curl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RELEASES_URL "https://api.github.com/repos/Urlifeisstupid1/3ds-menu-patches/releases/latest"

enum { UPD_CHECKING, UPD_NONE, UPD_AVAILABLE };

static struct {
    volatile int state;
    volatile bool quit;  // set on exit: stops a check in progress
    bool cia;            // which release file to fetch: the CIA, or the 3dsx when started from the Homebrew Launcher
    char version[32], url[512];
    Thread thread;
    u32 *socBuf;
} upd;

// True if version a is newer than b: "v0.4.1" > "0.4" (number by number, a missing number counts as 0).
static bool versionNewer(const char *a, const char *b)
{
    for (;;) {
        while (*a && !isdigit((unsigned char)*a)) a++;
        while (*b && !isdigit((unsigned char)*b)) b++;
        if (!*a && !*b) return false;
        char *ea, *eb;
        long x = strtol(a, &ea, 10), y = strtol(b, &eb, 10);
        if (x != y) return x > y;
        a = ea, b = eb;
    }
}

// The string value after "key" in JSON, from *from on; moves *from past it. False if there is none.
static bool jsonNext(const char **from, const char *key, char *out, size_t n)
{
    const char *p = strstr(*from, key);
    if (!p) return false;
    p += strlen(key);
    while (*p == ' ' || *p == ':') p++;
    if (*p++ != '"') return false;
    size_t k = 0;
    while (*p && *p != '"' && k + 1 < n) out[k++] = *p++;
    out[k] = 0;
    *from = p;
    return *p == '"';
}

typedef struct { char *data; size_t size, max; } UpdBuf;

static size_t updToBuf(char *p, size_t size, size_t n, void *ud)
{
    UpdBuf *b = ud;
    size_t len = size * n;
    if (b->size + len >= b->max) return 0;  // too big: fail
    memcpy(b->data + b->size, p, len);
    b->data[b->size += len] = 0;
    return len;
}

static int updAbort(void *ud, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un) { return upd.quit; }

static CURL *updCurl(const char *url)
{
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "menu-tweaks/" APP_VERSION);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CAINFO, "romfs:/cacert.pem");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, updAbort);
    return c;
}

static void updCheck(void *arg)
{
    UpdBuf b = { malloc(0x20000), 0, 0x20000 };
    CURL *c = b.data ? updCurl(RELEASES_URL) : NULL;
    bool found = false;
    if (c) {
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, updToBuf);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
        if (curl_easy_perform(c) == CURLE_OK) {
            const char *p = b.data, *suffix = upd.cia ? ".cia" : ".3dsx";
            if (jsonNext(&p, "\"tag_name\"", upd.version, sizeof upd.version) && versionNewer(upd.version, APP_VERSION))
                for (p = b.data; !found && jsonNext(&p, "\"browser_download_url\"", upd.url, sizeof upd.url);) {
                    size_t n = strlen(upd.url), k = strlen(suffix);
                    found = n > k && !strcmp(upd.url + n - k, suffix);
                }
        }
        curl_easy_cleanup(c);
    }
    free(b.data);
    upd.state = found ? UPD_AVAILABLE : UPD_NONE;
}

// Starts the check. Quietly finds nothing without a connection.
static void updStart(bool cia)
{
    upd.cia = cia;
    upd.state = UPD_NONE;
    upd.socBuf = memalign(0x1000, 0x100000);
    if (!upd.socBuf || R_FAILED(socInit(upd.socBuf, 0x100000))) return;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    upd.state = UPD_CHECKING;
    upd.thread = threadCreate(updCheck, NULL, 0x20000, prio + 1, -1, false);
    if (!upd.thread) upd.state = UPD_NONE;
}

static void updStop(void)
{
    upd.quit = true;
    if (upd.thread) { threadJoin(upd.thread, U64_MAX); threadFree(upd.thread); }
    if (upd.socBuf) { curl_global_cleanup(); socExit(); free(upd.socBuf); }
}

typedef struct {
    Handle cia;
    FILE *file;
    u64 offset;
    void (*progress)(int percent);
    int shown;
} UpdSink;

static size_t updToSink(char *p, size_t size, size_t n, void *ud)
{
    UpdSink *s = ud;
    size_t len = size * n;
    u32 written = 0;
    if (s->file ? fwrite(p, 1, len, s->file) != len
                : R_FAILED(FSFILE_Write(s->cia, &written, s->offset, p, len, 0)) || written != len)
        return 0;
    s->offset += len;
    return len;
}

static int updProgress(void *ud, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
    UpdSink *s = ud;
    int percent = total > 0 ? (int)(now * 100 / total) : 0;
    if (percent != s->shown) s->progress(s->shown = percent);
    return 0;
}

// Downloads the new release and installs it: the CIA through AM, or the 3dsx over path (the running
// one), through a temporary file so a failed download leaves the old one.
static bool updInstall(const char *path, void (*progress)(int))
{
    UpdSink s = { .progress = progress, .shown = -1 };
    char tmp[320];
    if (upd.cia) {
        if (R_FAILED(amInit())) return false;
        if (R_FAILED(AM_StartCiaInstall(MEDIATYPE_SD, &s.cia))) { amExit(); return false; }
    } else {
        snprintf(tmp, sizeof tmp, "%s.new", path);
        if (!(s.file = fopen(tmp, "wb"))) return false;
    }
    CURL *c = updCurl(upd.url);
    bool ok = c != NULL;
    if (c) {
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, updToSink);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, updProgress);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, &s);
        ok = curl_easy_perform(c) == CURLE_OK;
        curl_easy_cleanup(c);
    }
    if (upd.cia) {
        if (ok) ok = R_SUCCEEDED(AM_FinishCiaInstall(s.cia));
        else AM_CancelCIAInstall(s.cia);
        amExit();
    } else {
        ok = fclose(s.file) == 0 && ok;
        if (ok) { remove(path); ok = rename(tmp, path) == 0; }
        else remove(tmp);
    }
    return ok;
}

// Starts the newly installed CIA in place of this one.
static void updRelaunch(void)
{
    u64 id = 0;
    static u8 param[0x300], hmac[0x20];
    APT_GetProgramID(&id);
    APT_PrepareToDoApplicationJump(0, id, MEDIATYPE_SD);
    APT_DoApplicationJump(param, sizeof param, hmac);
}
