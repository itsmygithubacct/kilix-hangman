#ifndef HM_TEST_UTIL_H
#define HM_TEST_UTIL_H

#include <stdio.h>

static unsigned test_checks, test_failures;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        ++test_checks;                                                                \
        if (!(cond)) {                                                                \
            ++test_failures;                                                          \
            fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                             \
    } while (0)

#define CHECK_EQ_U(a, b)                                                              \
    do {                                                                              \
        unsigned long long va_ = (unsigned long long)(a), vb_ = (unsigned long long)(b); \
        ++test_checks;                                                                \
        if (va_ != vb_) {                                                             \
            ++test_failures;                                                          \
            fprintf(stderr, "  FAIL %s:%d: %s == %s (%llu vs %llu)\n", __FILE__, __LINE__, \
                    #a, #b, va_, vb_);                                                \
        }                                                                             \
    } while (0)

#define RUN(fn)                                                                       \
    do {                                                                              \
        unsigned before_ = test_failures;                                             \
        printf("- %s\n", #fn);                                                        \
        fn();                                                                         \
        if (test_failures != before_) printf("  ^ %u failure(s)\n", test_failures - before_); \
    } while (0)

static int test_summary(const char *suite)
{
    printf("%s: %u checks, %u failures\n", suite, test_checks, test_failures);
    return test_failures ? 1 : 0;
}

#endif
