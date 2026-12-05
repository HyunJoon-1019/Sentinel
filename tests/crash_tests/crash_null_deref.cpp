// =========================================================================
//  Sentinel — Crash Test: NULL pointer dereference
//  This program INTENTIONALLY CRASHES.
//  After the crash, verify that sentinel_crash_report.txt is generated
//  and contains the expected keywords.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>

int main() {
    Sentinel::SetThreadName("CrashTestMain");

    std::printf("[crash_null_deref] Starting...\n");
    std::fflush(stdout);

    // Populate the tracker with a few allocations
    int* a = new int(42);
    int* b = new int(99);
    delete a;
    (void)b;   // intentional leak — tests leak report path

    std::printf("[crash_null_deref] About to deref nullptr...\n");
    std::fflush(stdout);

    volatile int* p = nullptr;
    *p = 123;   // CRASH

    // Should never reach here
    return 1;
}
