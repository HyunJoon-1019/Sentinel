// =========================================================================
//  Sentinel -- Crash Test: Stack Overflow
//  Triggers EXCEPTION_STACK_OVERFLOW via infinite recursion.
//  Uses __try/__except to catch the exception and generate a report.
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>
#include <cstdio>

#if SENTINEL_PLATFORM_WINDOWS
#include <malloc.h>  // _resetstkoflw
#pragma warning(disable: 4717) // recursive on all control paths
#endif

#if defined(_MSC_VER)
#define NOINLINE_FUNC __declspec(noinline)
#else
#define NOINLINE_FUNC __attribute__((noinline))
#endif

// Consume stack space to trigger overflow quickly
NOINLINE_FUNC void recursive_bomb(volatile int depth) {
    volatile char buf[2048];
    buf[0] = static_cast<char>(depth);
    buf[2047] = buf[0];

    if (buf[2047] == 0 && depth > 99999)
        return; // unreachable, prevents optimization

    recursive_bomb(depth + 1);
}

int main() {
    Sentinel::Config cfg;
    cfg.mode         = Sentinel::TrackingMode::Full;
    cfg.generateDot  = true;
    cfg.generateJson = true;
    Sentinel::Init(cfg);
    Sentinel::SetThreadName("StackOverflowTester");

    std::printf("[crash_stack_overflow] About to recurse...\n");
    std::fflush(stdout);

#if SENTINEL_PLATFORM_WINDOWS
    // Use __try/__except to catch stack overflow and generate report manually
    __try {
        recursive_bomb(0);
    } __except(GetExceptionCode() == EXCEPTION_STACK_OVERFLOW
               ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        // Reset the guard page so we can use the stack again
        _resetstkoflw();

        std::printf("[crash_stack_overflow] Stack overflow caught! Generating report...\n");
        std::fflush(stdout);

        // Generate a minimal crash report
        using namespace Sentinel::Detail;
        CrashInfo info;
        info.exceptionCode  = EXCEPTION_STACK_OVERFLOW;
        info.exceptionName  = "EXCEPTION_STACK_OVERFLOW";
        info.faultAddress   = nullptr;
        info.instructionPtr = nullptr;
        info.crashThreadId  = GetCurrentThreadID();
        info.diagnosis      = "STACK OVERFLOW -- infinite recursion or excessive stack usage";

        FinalizeCrashReport(info);

        std::printf("[crash_stack_overflow] Report generated.\n");
        std::fflush(stdout);

        // Exit with non-zero code to indicate crash
        return 0xC00000FD;
    }
#else
    recursive_bomb(0);
#endif

    std::printf("[crash_stack_overflow] Should not reach here.\n");
    return 1;
}
