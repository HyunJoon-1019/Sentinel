#pragma once
//=============================================================================
//  Sentinel — C++ Crash Forensics Library
//
//  Usage (one translation unit):
//
//      #define SENTINEL_IMPLEMENTATION
//      #include <sentinel/sentinel.hpp>
//
//  All other files that need the public API:
//
//      #include <sentinel/sentinel.hpp>
//
//  Compile-time configuration (set BEFORE #include):
//      #define SENTINEL_TRACKING_MODE  SENTINEL_MODE_FULL   // 0-3
//
//  Run-time configuration:
//      Sentinel::Config cfg;
//      cfg.mode = Sentinel::TrackingMode::Full;
//      Sentinel::Configure(cfg);
//=============================================================================

#ifndef SENTINEL_MODE_OFF
    #define SENTINEL_MODE_OFF         0
#endif
#ifndef SENTINEL_MODE_LIGHTWEIGHT
    #define SENTINEL_MODE_LIGHTWEIGHT 1
#endif
#ifndef SENTINEL_MODE_SAMPLED
    #define SENTINEL_MODE_SAMPLED     2
#endif
#ifndef SENTINEL_MODE_FULL
    #define SENTINEL_MODE_FULL        3
#endif
#ifndef SENTINEL_TRACKING_MODE
    #define SENTINEL_TRACKING_MODE    SENTINEL_MODE_SAMPLED
#endif

// ── Include every component ────────────────────────────────────────────
#include "detail/platform.hpp"
#include "detail/config.hpp"
#include "detail/safe_writer.hpp"
#include "detail/stack_trace.hpp"
#include "detail/allocation_table.hpp"
#include "detail/thread_tracker.hpp"
#include "detail/thread_dumper.hpp"
#include "detail/cross_thread_analyzer.hpp"
#include "detail/report_text.hpp"
#include "detail/report_dot.hpp"
#include "detail/report_json.hpp"
#include "detail/event_store.hpp"
#include "detail/guard_page.hpp"
#include "detail/watchdog.hpp"
#include "detail/crash_handler.hpp"

#include <thread>

// ── Public API ─────────────────────────────────────────────────────────

namespace Sentinel {

/// Set a human-readable name for the calling thread.
/// Names appear in crash reports for easy identification.
inline void SetThreadName(const char* name) noexcept {
    Detail::gTlThreadGuard.EnsureRegistered();
    Detail::GetThreadTracker().SetName(name);
}

/// Explicitly initialise Sentinel.  Normally not needed — the library
/// auto-initialises on the first tracked allocation.
inline void Init(const Config& cfg = Config{}) noexcept {
    if (Detail::InitializedFlag().exchange(true)) return;
    Detail::GlobalConfig() = cfg;
    Detail::GuardPagesActive() = cfg.enableGuardPages;
    Detail::ProcessStartTime(); // anchor the epoch
    Detail::InstallCrashHandler();
    if (cfg.watchdogTimeoutMs > 0)
        Detail::GetWatchdog().Start(cfg.watchdogTimeoutMs);
    if (cfg.verbose)
        std::fprintf(stderr,
            "[Sentinel] Initialised (mode=%d, capacity=%zu, guard=%d)\n",
            static_cast<int>(cfg.mode), cfg.tableCapacity,
            cfg.enableGuardPages ? 1 : 0);
}

/// Start the deadlock watchdog.  Optional — call from main().
inline void StartWatchdog(uint32_t timeoutMs = 30000) noexcept {
    Detail::GetWatchdog().Start(timeoutMs);
}

/// Stop the deadlock watchdog.
inline void StopWatchdog() noexcept {
    Detail::GetWatchdog().Stop();
}

/// Call periodically from monitored threads to signal they're alive.
inline void Heartbeat() noexcept {
    Detail::Watchdog::Beat();
}

/// Register the calling thread for watchdog monitoring.
inline void MonitorThread() noexcept {
    Detail::gTlThreadGuard.EnsureRegistered();
    Detail::GetWatchdog().Monitor(Detail::GetCurrentThreadID());
}

// ── Sentinel::Thread — auto-naming thread wrapper ──────────────────────

/// A drop-in replacement for std::thread that automatically registers
/// with Sentinel and sets the thread name in crash reports.
class Thread {
public:
    template<typename Fn>
    Thread(const char* name, Fn&& fn) {
        Detail::InternalGuard guard;
        char* nc = static_cast<char*>(std::malloc(64));
        if (nc) { std::strncpy(nc, name, 63); nc[63] = '\0'; }
        thread_ = std::thread([nc, f = std::forward<Fn>(fn)]() mutable {
            if (nc) { SetThreadName(nc); std::free(nc); }
            f();
        });
    }

    ~Thread() { if (thread_.joinable()) thread_.join(); }

    void Join()   { if (thread_.joinable()) thread_.join(); }
    void Detach() { thread_.detach(); }
    bool Joinable() const { return thread_.joinable(); }
    std::thread::id GetId() const { return thread_.get_id(); }

    Thread(Thread&&) = default;
    Thread& operator=(Thread&&) = default;
    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

private:
    std::thread thread_;
};

} // namespace Sentinel

/// Record a user checkpoint event in the event ring buffer.
/// Use this to mark important points in your code for forensic analysis.
/// Example: SENTINEL_CHECKPOINT("entering critical section");
#define SENTINEL_CHECKPOINT(msg) \
    do { \
        Sentinel::Detail::GetEventStore().Push( \
            Sentinel::Detail::EventType::Checkpoint, \
            nullptr, 0, msg); \
    } while(0)

// ════════════════════════════════════════════════════════════════════════
// IMPLEMENTATION — define SENTINEL_IMPLEMENTATION in exactly ONE .cpp
// ════════════════════════════════════════════════════════════════════════

#ifdef SENTINEL_IMPLEMENTATION

namespace Sentinel { namespace Detail {

inline void EnsureInitialized() noexcept {
    if (!InitializedFlag().load(std::memory_order_acquire)) {
        Config cfg = GlobalConfig();
        cfg.mode = static_cast<TrackingMode>(SENTINEL_TRACKING_MODE);
        Sentinel::Init(cfg);
    }
}

}} // namespace Sentinel::Detail

// ── Global operator new / delete replacements ───────────────────────────

void* operator new(std::size_t size) {
    void* ptr;
    if (Sentinel::Detail::GuardPagesActive())
        ptr = Sentinel::Detail::GuardAlloc(size);
    else
        ptr = std::malloc(size);
    if (!ptr) throw std::bad_alloc();

    if (!Sentinel::Detail::gInSentinelInternal) {
        Sentinel::Detail::InternalGuard guard;
        Sentinel::Detail::EnsureInitialized();
        if (Sentinel::Detail::GlobalConfig().mode != Sentinel::TrackingMode::Off) {
            Sentinel::Detail::gTlThreadGuard.EnsureRegistered();
            Sentinel::Detail::GetAllocTable().RecordAlloc(
                ptr, size, Sentinel::Detail::ShouldCaptureStack());
        }
    }
    return ptr;
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    void* ptr;
    if (Sentinel::Detail::GuardPagesActive())
        ptr = Sentinel::Detail::GuardAlloc(size);
    else
        ptr = std::malloc(size);
    if (!ptr) return nullptr;
    if (!Sentinel::Detail::gInSentinelInternal) {
        Sentinel::Detail::InternalGuard guard;
        Sentinel::Detail::EnsureInitialized();
        if (Sentinel::Detail::GlobalConfig().mode != Sentinel::TrackingMode::Off) {
            Sentinel::Detail::gTlThreadGuard.EnsureRegistered();
            Sentinel::Detail::GetAllocTable().RecordAlloc(
                ptr, size, Sentinel::Detail::ShouldCaptureStack());
            Sentinel::Detail::GetEventStore().Push(
                Sentinel::Detail::EventType::Alloc, ptr, size);
        }
    }
    return ptr;
}

void* operator new[](std::size_t s)                          { return operator new(s); }
void* operator new[](std::size_t s, const std::nothrow_t& n) noexcept
                                                              { return operator new(s, n); }

void operator delete(void* ptr) noexcept {
    if (!ptr) return;
    if (!Sentinel::Detail::gInSentinelInternal) {
        Sentinel::Detail::InternalGuard guard;
        if (Sentinel::Detail::InitializedFlag().load(std::memory_order_acquire) &&
            Sentinel::Detail::GlobalConfig().mode != Sentinel::TrackingMode::Off) {
            bool wasDouble = !Sentinel::Detail::GetAllocTable().RecordFree(
                ptr, Sentinel::Detail::ShouldCaptureStack());
            Sentinel::Detail::GetEventStore().Push(
                wasDouble ? Sentinel::Detail::EventType::DoubleFree
                          : Sentinel::Detail::EventType::Free,
                ptr, 0);
        }
    }
    if (Sentinel::Detail::GuardPagesActive())
        Sentinel::Detail::GuardFree(ptr);
    else
        std::free(ptr);
}

void operator delete(void* p, std::size_t)             noexcept { operator delete(p); }
void operator delete(void* p, const std::nothrow_t&)   noexcept { operator delete(p); }
void operator delete[](void* p)                        noexcept { operator delete(p); }
void operator delete[](void* p, std::size_t)           noexcept { operator delete(p); }

// ── Leak detector (runs at process exit) ────────────────────────────────

namespace Sentinel { namespace Detail {

struct LeakDetector {
    ~LeakDetector() {
        if (!InitializedFlag().load(std::memory_order_acquire)) return;
        if (!GlobalConfig().trackLeaks) return;
        InternalGuard guard;

        size_t alive = GetAllocTable().AliveCount();
        if (alive == 0) return;

        static char leakBuf[REPORT_BUF_SIZE];
        SafeWriter w(leakBuf, REPORT_BUF_SIZE);

        char timeBuf[64]; FormatWallTime(timeBuf, sizeof(timeBuf));
        w.Separator('=');
        w.Line("  Sentinel Leak Report");
        w.Write("  Generated: "); w.Line(timeBuf);
        w.Separator('=');
        w.Line();
        w.Write("  Detected "); w.WriteUint(alive); w.Line(" leaked allocation(s):");
        w.Line();

        // Group by thread for easier analysis
        size_t n = 0;
        GetAllocTable().ForEachAlive([&](const AllocationRecord& r) {
            if (n >= 100) return;
            ++n;
            w.Write("  Leak #"); w.WriteUint(n); w.Line();
            w.Write("    Address: "); w.WritePtr(r.address); w.Line();
            w.Write("    Size:    "); w.WriteUint(r.size); w.Line(" bytes");
            w.Write("    Thread:  TID "); w.WriteUint(r.allocThread);
            { const char* nm = GetThreadTracker().GetThreadName(r.allocThread);
              if (nm) { w.Write(" \""); w.Write(nm); w.Put('"'); } }
            w.Line();
            if (r.allocTrace.depth > 0) {
                w.Line("    Stack:");
                WriteCompactFrames(w, r.allocTrace);
            }
            w.Line();
        });
        if (alive > 100) {
            w.Write("  ... and "); w.WriteUint(alive - 100); w.Line(" more.");
        }
        w.Separator('=');

        char path[512];
        BuildPath(path, sizeof(path), GlobalConfig().reportDir,
                  "sentinel_leak_report.txt");
        EnsureDirectory(GlobalConfig().reportDir);
        w.FlushToFile(path);

        if (GlobalConfig().verbose)
            std::fprintf(stderr, "[Sentinel] %zu leak(s) -- see %s\n", alive, path);
    }
};

inline LeakDetector gLeakDetector;

}} // namespace Sentinel::Detail

#endif // SENTINEL_IMPLEMENTATION
