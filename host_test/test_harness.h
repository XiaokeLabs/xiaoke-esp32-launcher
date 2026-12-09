#pragma once

#include <cstdio>
#include <cstring>

struct TestStats {
    int passed;
    int failed;
};

inline void expect_true(TestStats *stats, bool cond, const char *expr, const char *file, int line)
{
    if (!cond) {
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
        stats->failed++;
    } else {
        stats->passed++;
    }
}

inline void expect_streq(TestStats *stats, const char *actual, const char *expected, const char *file, int line)
{
    const char *shown = actual ? actual : "(null)";
    if (!actual || std::strcmp(actual, expected) != 0) {
        std::fprintf(stderr, "FAIL %s:%d: got \"%s\" expected \"%s\"\n", file, line, shown, expected);
        stats->failed++;
    } else {
        stats->passed++;
    }
}

#define EXPECT(stats, cond) expect_true((stats), (cond), #cond, __FILE__, __LINE__)
#define EXPECT_STREQ(stats, actual, expected) expect_streq((stats), (actual), (expected), __FILE__, __LINE__)
