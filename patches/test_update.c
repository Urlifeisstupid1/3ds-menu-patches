// gcc -I source -o test_update patches/test_update.c && ./test_update
#include <assert.h>
#include <stdio.h>
#include "release.h"

int main(void)
{
    assert(!versionNewer("0.4", "0.4.0") && !versionNewer("0.4.0", "0.4"));
    assert(versionNewer("0.10", "0.9") && !versionNewer("0.9", "0.10"));
    assert(versionNewer("v1.0", "0.9.9") && versionNewer("0.4.1", "0.4.0") && !versionNewer("0.4.0", "0.4.0"));

    // shaped like GitHub's answer: pretty-printed, the CIA and 3dsx among other files
    const char *json = "{\n  \"tag_name\": \"0.4.1\",\n  \"assets\": [\n"
                       "    { \"browser_download_url\": \"https://github.com/x/y/releases/download/0.4.1/menu-tweaks.3dsx\" },\n"
                       "    { \"browser_download_url\": \"https://github.com/x/y/releases/download/0.4.1/menu-tweaks.cia\" }\n  ]\n}";
    const char *p = json;
    char v[32], url[512];
    assert(jsonNext(&p, "\"tag_name\"", v, sizeof v) && !strcmp(v, "0.4.1"));
    assert(jsonNext(&p, "\"browser_download_url\"", url, sizeof url) && strstr(url, ".3dsx"));
    assert(jsonNext(&p, "\"browser_download_url\"", url, sizeof url) && strstr(url, ".cia"));
    assert(!jsonNext(&p, "\"browser_download_url\"", url, sizeof url));
    // a value too long for the buffer is refused, not cut off and used
    p = json;
    char small[4];
    assert(!jsonNext(&p, "\"tag_name\"", small, sizeof small));
    puts("update ok");
    return 0;
}
