// =========================================================================
//  Sentinel — Crash Test: Buffer overflow with guard pages
//  When guard pages are enabled, writing past the end of an allocation
//  immediately triggers ACCESS_VIOLATION / SIGSEGV.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>
#include <cstring>

int main() {
    // Enable guard pages before first allocation
    Sentinel::Config cfg;
    cfg.mode             = Sentinel::TrackingMode::Full;
    cfg.enableGuardPages = true;
    cfg.generateDot      = true;
    cfg.generateJson     = true;
    Sentinel::Init(cfg);
    Sentinel::SetThreadName("GuardPageTester");

    std::printf("[crash_buffer_overflow] Guard pages enabled.\n");
    std::fflush(stdout);

    // Allocate a small buffer
    char* buf = new char[16];
    std::printf("[crash_buffer_overflow] Allocated 16 bytes at %p\n",
                static_cast<void*>(buf));
    std::fflush(stdout);

    // Normal write (should work fine)
    std::memset(buf, 'A', 16);

    // Buffer overflow — write past the end → guard page → CRASH
    std::printf("[crash_buffer_overflow] About to overflow...\n");
    std::fflush(stdout);

    buf[16] = 'X';   // CRASH — access guard page

    // Should never reach here
    return 1;
}
