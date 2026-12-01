#pragma once
/* Minimal test harness: CHECK keeps going after a failure so one run shows every problem. */
#include <stdio.h>

static int check_count, check_fails;
static const char *check_test = "";

#define CHECK(c)                                                                         \
    do {                                                                                 \
        check_count++;                                                                   \
        if (!(c)) {                                                                      \
            check_fails++;                                                               \
            printf("  FAIL %s, line %d: %s\n", check_test, __LINE__, #c);                \
        }                                                                                \
    } while (0)

#define RUN(fn)            \
    do {                   \
        check_test = #fn;  \
        fn();              \
    } while (0)

static inline int check_done(const char *suite)
{
    printf("%-10s %4d checks, %d failed\n", suite, check_count, check_fails);
    return check_fails != 0;
}
