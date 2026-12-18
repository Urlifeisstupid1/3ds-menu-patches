// Reading GitHub's release answer: plain C, so patches/test_update.c can check it on a PC.
#pragma once
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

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
