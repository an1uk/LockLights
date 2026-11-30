/* Unit tests for src/parse.c (the parsers for update-check data).
 * Portable C; build and run with tests/run-tests.ps1, or any C compiler:
 *   cc -I src src/parse.c tests/test_parse.c -o test_parse && ./test_parse */

#include <stdio.h>
#include <string.h>
#include "parse.h"

static int failures, checks;

#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void TestParseTag(void)
{
    char t[32];
    CHECK(LL_ParseTag("{\"tag_name\": \"v1.4.3\", \"x\": 1}", t, sizeof t) && strcmp(t, "1.4.3") == 0);
    CHECK(LL_ParseTag("{\"tag_name\":\"2.0\"}", t, sizeof t) && strcmp(t, "2.0") == 0);
    CHECK(LL_ParseTag("{\"tag_name\":\"V10\"}", t, sizeof t) && strcmp(t, "10") == 0);
    /* Rejected: missing, empty, letters, path tricks, too many parts/digits. */
    CHECK(!LL_ParseTag("{\"name\":\"v1.0.0\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"v1.0.0-beta\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"..\\\\..\\\\x\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"1..2\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"1.2.3.4\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"123456\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"1.2.\"}", t, sizeof t));
    CHECK(!LL_ParseTag("{\"tag_name\":\"1.2.3", t, sizeof t));   /* unterminated */
    /* Respects the buffer size. */
    char tiny[4];
    CHECK(!LL_ParseTag("{\"tag_name\":\"1.2.3\"}", tiny, sizeof tiny));
    CHECK(LL_ParseTag("{\"tag_name\":\"1.2\"}", tiny, sizeof tiny) && strcmp(tiny, "1.2") == 0);
}

static void TestCompareVersions(void)
{
    CHECK(LL_CompareVersions("1.4.3", "1.4.3") == 0);
    CHECK(LL_CompareVersions("1.4.10", "1.4.9") > 0);
    CHECK(LL_CompareVersions("1.4", "1.4.0") == 0);
    CHECK(LL_CompareVersions("2", "1.9.9") > 0);
    CHECK(LL_CompareVersions("1.3.0", "1.4.0") < 0);
    CHECK(LL_CompareVersions("99999999999999999999", "1") > 0);   /* no overflow */
}

static void TestFindSum(void)
{
    const char *sums =
        "bb03656f575eed95f9640845794acfa26cc5943de6a7a669c311383924a90769  LockLights-1.0.0-portable-arm64.zip\r\n"
        "5885106ea0d9875410d51b8df96b10ea6d409c4953bb2513cdd8538330cc15b2  LockLights-1.0.0-setup.exe\n";
    char h[65];
    CHECK(LL_FindSum(sums, "LockLights-1.0.0-setup.exe", h) &&
          strcmp(h, "5885106ea0d9875410d51b8df96b10ea6d409c4953bb2513cdd8538330cc15b2") == 0);
    CHECK(LL_FindSum(sums, "LockLights-1.0.0-portable-arm64.zip", h) && h[0] == 'b');
    CHECK(!LL_FindSum(sums, "LockLights-1.0.0", h));               /* prefix only */
    CHECK(!LL_FindSum(sums, "setup.exe", h));                       /* suffix only */
    CHECK(!LL_FindSum("zz03656f575eed95f9640845794acfa26cc5943de6a7a669c311383924a90769  a.exe", "a.exe", h));
    CHECK(!LL_FindSum("", "a.exe", h));
}

int main(void)
{
    TestParseTag();
    TestCompareVersions();
    TestFindSum();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
