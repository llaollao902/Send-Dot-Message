/* test_util.h -- minimal test harness + helpers shared by the test programs. */
#ifndef MW_TEST_UTIL_H
#define MW_TEST_UTIL_H

#include <stdio.h>
#include <string.h>

static int g_checks, g_failed;

#define CHECK(cond, ...) do { g_checks++; if (!(cond)) { g_failed++; \
    printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define TEST_BEGIN(name) printf("== %s\n", name)
#define TEST_END() do { printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASSED", \
                         g_checks, g_failed); return g_failed ? 1 : 0; } while (0)

#endif
