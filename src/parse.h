#pragma once
#include <stddef.h>

/* Parsers for data LockLights reads from the internet (the update check).
 * Plain, portable C with no Windows headers, so the same code is built
 * into the app and fuzzed on Linux (see fuzz/ and .clusterfuzzlite/).
 * All inputs are NUL-terminated strings. */

/* Copy the version from a GitHub release JSON's "tag_name": "v1.2.3" into
 * tag (without the "v"). Accepts only N, N.N or N.N.N with up to 5 digits
 * per part. Returns 1 on success, 0 if absent, malformed or too long. */
int LL_ParseTag(const char *json, char *tag, size_t cap);

/* Compare dotted versions "1.2.3": -1 if a < b, 0 if equal, 1 if a > b. */
int LL_CompareVersions(const char *a, const char *b);

/* Find the SHA-256 for `name` in a SHA256SUMS.txt ("<64 hex>  <name>" per
 * line) and copy it to hex. Returns 1 if found, 0 otherwise. */
int LL_FindSum(const char *sums, const char *name, char hex[65]);
