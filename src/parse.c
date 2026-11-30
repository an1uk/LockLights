/* Parsers for data LockLights reads from the internet. Kept free of
 * Windows headers so they can be fuzzed on Linux; see parse.h. */

#include "parse.h"
#include <string.h>

int LL_ParseTag(const char *json, char *tag, size_t cap)
{
    if (!json || !tag || cap < 2) return 0;
    const char *p = strstr(json, "\"tag_name\"");
    if (!p) return 0;
    p = strchr(p + 10, ':');
    if (!p) return 0;
    p = strchr(p, '"');
    if (!p) return 0;
    p++;
    if (*p == 'v' || *p == 'V') p++;

    /* Only digits and single dots: the version becomes part of a download
     * URL and a file name, so nothing else may get through. */
    size_t n = 0;
    int parts = 1, digits = 0;
    while (p[n] && p[n] != '"') {
        char c = p[n];
        if (n + 1 >= cap) return 0;                     /* too long */
        if (c >= '0' && c <= '9') {
            if (++digits > 5) return 0;
        } else if (c == '.' && digits > 0 && parts < 3) {
            parts++;
            digits = 0;
        } else {
            return 0;
        }
        tag[n++] = c;
    }
    tag[n] = 0;
    return digits > 0 && p[n] == '"';
}

/* Read one dotted part, saturating instead of overflowing. */
static long ReadPart(const char **s)
{
    long v = 0;
    while (**s >= '0' && **s <= '9') {
        if (v < 1000000) v = v * 10 + (**s - '0');
        (*s)++;
    }
    if (**s == '.') (*s)++;
    return v;
}

int LL_CompareVersions(const char *a, const char *b)
{
    if (!a || !b) return 0;
    for (int i = 0; i < 3; i++) {
        long va = ReadPart(&a), vb = ReadPart(&b);
        if (va != vb) return va < vb ? -1 : 1;
    }
    return 0;
}

static int IsHex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int LL_FindSum(const char *sums, const char *name, char hex[65])
{
    if (!sums || !name || !hex) return 0;
    size_t nameLen = strlen(name);
    for (const char *line = sums; line && *line; ) {
        const char *end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        while (len && (line[len - 1] == '\r' || line[len - 1] == ' ')) len--;
        /* "<64 hex><2 spaces><name>" */
        if (len > 66 && len - 66 == nameLen &&
            line[64] == ' ' && line[65] == ' ' &&
            memcmp(line + 66, name, nameLen) == 0) {
            for (int i = 0; i < 64; i++) {
                if (!IsHex(line[i])) return 0;
                hex[i] = line[i];
            }
            hex[64] = 0;
            return 1;
        }
        line = end ? end + 1 : NULL;
    }
    return 0;
}
