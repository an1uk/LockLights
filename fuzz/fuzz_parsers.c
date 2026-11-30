/* libFuzzer target for the parsers that read data from the internet
 * (src/parse.c): the GitHub release JSON, version strings and the
 * SHA256SUMS.txt file. Run by ClusterFuzzLite with AddressSanitizer and
 * UndefinedBehaviorSanitizer (.clusterfuzzlite/, .github/workflows/fuzz.yml). */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "parse.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    /* The parsers take NUL-terminated text, as the app passes them. */
    char *s = malloc(size + 1);
    if (!s) return 0;
    memcpy(s, data, size);
    s[size] = 0;

    char tag[32], hex[65];
    if (LL_ParseTag(s, tag, sizeof tag)) {
        /* A tag that parses must stay within its buffer and compare sanely. */
        if (strlen(tag) >= sizeof tag) abort();
        if (LL_CompareVersions(tag, tag) != 0) abort();
        (void)LL_CompareVersions(tag, "1.4.4");
    }
    if (LL_FindSum(s, "LockLights-1.4.4-setup.exe", hex) && strlen(hex) != 64) abort();
    (void)LL_CompareVersions(s, s + size / 2);

    /* Small buffers must be respected too. */
    char tiny[4];
    if (LL_ParseTag(s, tiny, sizeof tiny) && strlen(tiny) >= sizeof tiny) abort();

    free(s);
    return 0;
}
