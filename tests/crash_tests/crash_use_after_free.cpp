// =========================================================================
//  Sentinel -- Crash Test: Use-After-Free
//  Allocates with guard pages, frees, then accesses freed memory.
//  Guard pages ensure the freed memory is immediately unmapped.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>

int main() {
    Sentinel::Config cfg;
    cfg.mode             = Sentinel::TrackingMode::Full;
    cfg.enableGuardPages = true;
    cfg.generateDot      = true;
    cfg.generateJson     = true;
    Sentinel::Init(cfg);
    Sentinel::SetThreadName("UAF-Tester");

    std::printf("[crash_use_after_free] Guard pages enabled.\n");
    std::fflush(stdout);

    int* p = new int(42);
    std::printf("[crash_use_after_free] Allocated at %p, value=%d\n",
                static_cast<void*>(p), *p);

    delete p;
    std::printf("[crash_use_after_free] Freed. Now accessing freed memory...\n");
    std::fflush(stdout);

    // This access hits unmapped pages -> ACCESS_VIOLATION
    volatile int val = *p;
    std::printf("[crash_use_after_free] Should not reach: val=%d\n", val);

    return 1;
}
