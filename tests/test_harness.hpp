#pragma once
//=============================================================================
//  Minimal test harness — no external dependencies.
//=============================================================================
#include <cstdio>
#include <cstring>

namespace SentinelTest {

inline int gPassCount = 0;
inline int gFailCount = 0;
inline int gTestCount = 0;

inline void Assert(bool ok, const char* msg, const char* file, int line) {
    ++gTestCount;
    if (ok) { ++gPassCount; }
    else    { ++gFailCount; std::printf("  FAIL: %s  (%s:%d)\n", msg, file, line); }
}

inline void PrintSummary() {
    std::printf("\n========================================\n");
    std::printf("  Tests: %d | Pass: %d | Fail: %d\n",
                gTestCount, gPassCount, gFailCount);
    std::printf("========================================\n");
}

} // namespace SentinelTest

#define TEST_ASSERT(expr, msg)  SentinelTest::Assert((expr), (msg), __FILE__, __LINE__)
#define TEST_ASSERT_TRUE(expr)  TEST_ASSERT((expr),  #expr)
#define TEST_ASSERT_FALSE(expr) TEST_ASSERT(!(expr), "NOT " #expr)
#define TEST_ASSERT_EQ(a, b)   TEST_ASSERT((a) == (b), #a " == " #b)
#define TEST_ASSERT_NE(a, b)   TEST_ASSERT((a) != (b), #a " != " #b)
#define TEST_ASSERT_GT(a, b)   TEST_ASSERT((a) >  (b), #a " > " #b)
