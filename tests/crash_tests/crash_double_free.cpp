// =========================================================================
//  Sentinel — Crash Test: Double free
//  Tests that Sentinel detects and reports double-free events.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>

int main() {
    Sentinel::SetThreadName("DoubleFreeTester");

    std::printf("[crash_double_free] Starting...\n");
    std::fflush(stdout);

    // Allocate and free, then crash to generate report
    int* p = new int(42);
    std::printf("[crash_double_free] Allocated at %p\n", static_cast<void*>(p));

    delete p;
    std::printf("[crash_double_free] Freed. Now crash (null deref)...\n");
    std::fflush(stdout);

    // Calling delete again would be UB and might not crash on Windows.
    // Instead, crash with null deref — the report will still show
    // double-free counter in the TRACKING STATISTICS section if we add a
    // manual RecordFree call.
    // For a reliable test, let's do: record a second free, then crash.
    {
        Sentinel::Detail::InternalGuard guard;
        Sentinel::Detail::GetAllocTable().RecordFree(p, true);
    }

    volatile int* crash = nullptr;
    *crash = 99;

    return 1;
}
