// =========================================================================
//  Sentinel — Unit Tests  (non-crash, returns 0 on success / 1 on failure)
//  Does NOT define SENTINEL_IMPLEMENTATION so operator new/delete stays
//  default — we test internal components directly.
// =========================================================================
#include "test_harness.hpp"

#include <sentinel/detail/platform.hpp>
#include <sentinel/detail/config.hpp>
#include <sentinel/detail/safe_writer.hpp>
#include <sentinel/detail/stack_trace.hpp>
#include <sentinel/detail/allocation_table.hpp>
#include <sentinel/detail/thread_tracker.hpp>
#include <sentinel/detail/cross_thread_analyzer.hpp>
#include <sentinel/detail/report_text.hpp>
#include <sentinel/detail/report_dot.hpp>
#include <sentinel/detail/report_json.hpp>
#include <sentinel/detail/guard_page.hpp>
#include <sentinel/detail/watchdog.hpp>
#include <sentinel/sentinel.hpp>

#include <cstring>
#include <thread>
#include <atomic>

// ── Prevent the compiler from inlining these helpers ────────────────────
#if SENTINEL_PLATFORM_WINDOWS
  #define NOINLINE __declspec(noinline)
#else
  #define NOINLINE __attribute__((noinline))
#endif

// =====================================================================
//  SafeWriter
// =====================================================================
void TestSafeWriter() {
    std::printf("--- SafeWriter ---\n");

    char buf[256];
    Sentinel::Detail::SafeWriter w(buf, sizeof(buf));
    w.Write("Hello");
    w.Put(' ');
    w.WriteUint(42);
    w.Put(' ');
    w.WritePtr(reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234)));
    w.Terminate();

    TEST_ASSERT(std::strstr(buf, "Hello") != nullptr,  "contains Hello");
    TEST_ASSERT(std::strstr(buf, "42")    != nullptr,  "contains 42");
    TEST_ASSERT(std::strstr(buf, "1234")  != nullptr,  "contains 1234");

    // Duration formatting
    char buf2[64];
    Sentinel::Detail::SafeWriter w2(buf2, sizeof(buf2));
    w2.WriteDuration(1234567);   // 1.234s
    w2.Terminate();
    TEST_ASSERT(std::strstr(buf2, "1.234s") != nullptr, "duration 1.234s");

    std::printf("\n");
}

// =====================================================================
//  Stack trace
// =====================================================================
NOINLINE void StackHelper2(Sentinel::Detail::CompactTrace& t) { t.Capture(0); }
NOINLINE void StackHelper1(Sentinel::Detail::CompactTrace& t) { StackHelper2(t); }

void TestStackTrace() {
    std::printf("--- StackTrace ---\n");

    Sentinel::Detail::CompactTrace ct;
    StackHelper1(ct);
    TEST_ASSERT(ct.depth > 0,                    "captured frames > 0");
    TEST_ASSERT(ct.frames[0] != nullptr,         "frame[0] non-null");

    if (ct.depth > 0) {
        Sentinel::Detail::ResolvedFrame rf;
        Sentinel::Detail::ResolveFrame(ct.frames[0], rf);
        TEST_ASSERT(rf.func[0] != '\0',          "function name resolved");
        std::printf("    frame[0] = %s\n", rf.func);
    }

    Sentinel::Detail::FullTrace ft;
    ft.Capture(0);
    TEST_ASSERT(ft.depth > 0, "FullTrace captured");

    std::printf("\n");
}

// =====================================================================
//  Allocation tracking
// =====================================================================
void TestAllocTracking() {
    std::printf("--- AllocationTracking ---\n");

    auto& tbl = Sentinel::Detail::GetAllocTable();
    size_t prevAlive = tbl.AliveCount();
    size_t prevTotal = tbl.TotalAllocs();

    void* p1 = reinterpret_cast<void*>(static_cast<uintptr_t>(0xAA001000));
    tbl.RecordAlloc(p1, 256, true);
    TEST_ASSERT_EQ(tbl.AliveCount(),  prevAlive + 1);
    TEST_ASSERT_EQ(tbl.TotalAllocs(), prevTotal + 1);

    // Find
    const auto* r = tbl.FindByAddress(p1);
    TEST_ASSERT(r != nullptr, "FindByAddress found");
    if (r) {
        TEST_ASSERT_EQ(r->size, size_t(256));
        TEST_ASSERT(r->state.load() == Sentinel::Detail::AllocState::Alive, "Alive");
        TEST_ASSERT(r->allocTrace.depth > 0, "stack captured");
    }

    // Free
    TEST_ASSERT_TRUE(tbl.RecordFree(p1, true));
    TEST_ASSERT_EQ(tbl.AliveCount(), prevAlive);

    const auto* fr = tbl.FindByAddress(p1);
    TEST_ASSERT(fr != nullptr, "freed record kept");
    if (fr) {
        TEST_ASSERT(fr->state.load() == Sentinel::Detail::AllocState::Freed, "Freed");
        TEST_ASSERT(fr->freeThread != 0, "free thread set");
    }

    // Double-free
    size_t prevDbl = tbl.DoubleFrees();
    tbl.RecordFree(p1, false);
    TEST_ASSERT(tbl.DoubleFrees() > prevDbl, "double-free detected");

    // FindNearest
    void* p2 = reinterpret_cast<void*>(static_cast<uintptr_t>(0xAA002000));
    tbl.RecordAlloc(p2, 512, false);
    uintptr_t nearAddr = static_cast<uintptr_t>(0xAA002000) + 512 + 8;
    const auto* nr = tbl.FindNearest(nearAddr);
    TEST_ASSERT(nr != nullptr && nr->address == p2, "FindNearest ok");
    tbl.RecordFree(p2, false);

    std::printf("\n");
}

// =====================================================================
//  Thread tracking
// =====================================================================
void TestThreadTracking() {
    std::printf("--- ThreadTracking ---\n");

    auto& trk = Sentinel::Detail::GetThreadTracker();
    int slot = trk.RegisterThread();
    TEST_ASSERT(slot >= 0, "register ok");

    uint32_t myTid = Sentinel::Detail::GetCurrentThreadID();
    const auto* rec = trk.FindThread(myTid);
    TEST_ASSERT(rec != nullptr, "find current thread");
    if (rec)
        TEST_ASSERT(rec->state.load() == Sentinel::Detail::ThreadRecord::RUNNING,
                    "RUNNING");

    trk.SetName("TestMainThread");
    const char* nm = trk.GetThreadName(myTid);
    TEST_ASSERT(nm && std::strcmp(nm, "TestMainThread") == 0, "name set");

    // Other thread
    uint32_t otherTid = 0;
    std::thread t([&]() {
        Sentinel::Detail::gTlThreadGuard.EnsureRegistered();
        otherTid = Sentinel::Detail::GetCurrentThreadID();
        Sentinel::Detail::GetThreadTracker().SetName("OtherThread");
    });
    t.join();
    TEST_ASSERT(otherTid != 0, "other tid captured");
    const char* on = trk.GetThreadName(otherTid);
    TEST_ASSERT(on && std::strcmp(on, "OtherThread") == 0, "other name");

    std::printf("\n");
}

// =====================================================================
//  Cross-thread analysis
// =====================================================================
void TestCrossThreadAnalysis() {
    std::printf("--- CrossThreadAnalysis ---\n");

    auto& tbl = Sentinel::Detail::GetAllocTable();
    void* p = reinterpret_cast<void*>(static_cast<uintptr_t>(0xCC001000));
    tbl.RecordAlloc(p, 64, true);
    tbl.RecordFree(p, true);

    // Simulate cross-thread by patching the free-thread field
    auto* mr = const_cast<Sentinel::Detail::AllocationRecord*>(tbl.FindByAddress(p));
    TEST_ASSERT(mr != nullptr, "record exists");
    if (mr) {
        uint32_t origFree = mr->freeThread;
        mr->freeThread = origFree + 1;       // different thread
        uint32_t crashTid = origFree + 2;     // yet another thread

        auto diag = Sentinel::Detail::AnalyzeCrossThread(mr, crashTid);
        TEST_ASSERT_TRUE(diag.isCrossThread);
        TEST_ASSERT_TRUE(diag.threeWay);
        TEST_ASSERT_TRUE(diag.allocFreeDifferent);
        TEST_ASSERT_TRUE(diag.freeCrashDifferent);
        TEST_ASSERT(diag.message[0] != '\0', "diagnosis not empty");
        std::printf("    diag: %.80s...\n", diag.message);

        // Restore so we don't pollute state
        mr->freeThread = origFree;
    }
    std::printf("\n");
}

// =====================================================================
//  Report generation (without crash)
// =====================================================================
void TestReportGeneration() {
    std::printf("--- ReportGeneration ---\n");

    Sentinel::Detail::CrashInfo info;
    info.exceptionName  = "TEST_EXCEPTION";
    info.exceptionCode  = 0xC0000005;
    info.faultAddress   = reinterpret_cast<void*>(static_cast<uintptr_t>(0xDEADBEEF));
    info.crashThreadId  = Sentinel::Detail::GetCurrentThreadID();
    info.diagnosis      = "TEST: Simulated crash";
    info.crashTrace.Capture(0);

    static char buf[Sentinel::Detail::REPORT_BUF_SIZE];
    Sentinel::Detail::SafeWriter w(buf, sizeof(buf));
    Sentinel::Detail::GenerateTextReport(w, info);
    w.Terminate();

    TEST_ASSERT(w.Size() > 200,                             "report length");
    TEST_ASSERT(std::strstr(buf, "Sentinel Crash Report"),   "header");
    TEST_ASSERT(std::strstr(buf, "TEST_EXCEPTION"),          "exception name");
    TEST_ASSERT(std::strstr(buf, "CRASH STACKTRACE"),        "stack section");
    TEST_ASSERT(std::strstr(buf, "ALL THREAD STACKS"),       "thread section");
    TEST_ASSERT(std::strstr(buf, "CROSS-THREAD OPERATIONS"), "cross-thread section");

    bool written = w.FlushToFile("_test_sentinel_report.txt");
    TEST_ASSERT(written, "file write ok");

    std::printf("    report size: %zu bytes\n", w.Size());
    std::printf("\n");
}

// =====================================================================
//  Phase 2: DOT report
// =====================================================================
void TestDotReport() {
    std::printf("--- DotReport ---\n");

    Sentinel::Detail::CrashInfo info;
    info.exceptionName  = "TEST";
    info.exceptionCode  = 0xC0000005;
    info.faultAddress   = reinterpret_cast<void*>(static_cast<uintptr_t>(0xBEEF));
    info.crashThreadId  = Sentinel::Detail::GetCurrentThreadID();
    info.diagnosis      = "TEST";
    info.crashTrace.Capture(0);

    static char buf[Sentinel::Detail::REPORT_BUF_SIZE / 2];
    Sentinel::Detail::SafeWriter w(buf, sizeof(buf));
    Sentinel::Detail::GenerateDotReport(w, info);
    w.Terminate();

    TEST_ASSERT(w.Size() > 50,                         "dot has content");
    TEST_ASSERT(std::strstr(buf, "digraph"),            "dot has digraph");
    TEST_ASSERT(std::strstr(buf, "crash"),              "dot has crash node");
    TEST_ASSERT(std::strstr(buf, "fillcolor"),          "dot has colors");
    TEST_ASSERT(std::strstr(buf, "}"),                  "dot is closed");

    std::printf("    dot size: %zu bytes\n", w.Size());
    std::printf("\n");
}

// =====================================================================
//  Phase 2: JSON report
// =====================================================================
void TestJsonReport() {
    std::printf("--- JsonReport ---\n");

    Sentinel::Detail::CrashInfo info;
    info.exceptionName  = "TEST_JSON";
    info.exceptionCode  = 42;
    info.faultAddress   = reinterpret_cast<void*>(static_cast<uintptr_t>(0xABCD));
    info.crashThreadId  = Sentinel::Detail::GetCurrentThreadID();
    info.diagnosis      = "JSON test crash";
    info.crashTrace.Capture(0);

    static char buf[Sentinel::Detail::REPORT_BUF_SIZE];
    Sentinel::Detail::SafeWriter w(buf, sizeof(buf));
    Sentinel::Detail::GenerateJsonReport(w, info);
    w.Terminate();

    TEST_ASSERT(w.Size() > 100,                             "json has content");
    TEST_ASSERT(std::strstr(buf, "\"sentinel_version\""),    "json has version");
    TEST_ASSERT(std::strstr(buf, "\"crash\""),               "json has crash");
    TEST_ASSERT(std::strstr(buf, "\"stacktrace\""),          "json has stacktrace");
    TEST_ASSERT(std::strstr(buf, "\"statistics\""),          "json has statistics");
    TEST_ASSERT(std::strstr(buf, "\"threads\""),             "json has threads");
    TEST_ASSERT(std::strstr(buf, "\"TEST_JSON\""),           "json has exception name");
    TEST_ASSERT(buf[0] == '{',                               "json starts with {");

    std::printf("    json size: %zu bytes\n", w.Size());
    std::printf("\n");
}

// =====================================================================
//  Phase 2: Performance modes
// =====================================================================
void TestPerformanceModes() {
    std::printf("--- PerformanceModes ---\n");

    // Test that ShouldCaptureStack respects the config
    auto& cfg = Sentinel::Detail::GlobalConfig();

    Sentinel::TrackingMode origMode = cfg.mode;

    cfg.mode = Sentinel::TrackingMode::Off;
    TEST_ASSERT_FALSE(Sentinel::Detail::ShouldCaptureStack());

    cfg.mode = Sentinel::TrackingMode::Lightweight;
    TEST_ASSERT_FALSE(Sentinel::Detail::ShouldCaptureStack());

    cfg.mode = Sentinel::TrackingMode::Full;
    TEST_ASSERT_TRUE(Sentinel::Detail::ShouldCaptureStack());

    // Sampled: every 100th should capture (reset counter first)
    cfg.mode = Sentinel::TrackingMode::Sampled;
    cfg.sampleRate = 10;
    int captured = 0;
    for (int i = 0; i < 100; ++i) {
        if (Sentinel::Detail::ShouldCaptureStack()) ++captured;
    }
    TEST_ASSERT_EQ(captured, 10);

    cfg.mode = origMode;
    cfg.sampleRate = 100;
    std::printf("    sampled: %d/100 captured (expect 10)\n", captured);
    std::printf("\n");
}

// =====================================================================
//  Phase 2: Sentinel::Thread wrapper
// =====================================================================
void TestSentinelThread() {
    std::printf("--- SentinelThread ---\n");

    std::atomic<bool> ran{false};
    uint32_t capturedTid = 0;

    {
        Sentinel::Thread t("WorkerThread", [&]() {
            ran.store(true);
            capturedTid = Sentinel::Detail::GetCurrentThreadID();
        });
        t.Join();
    }

    TEST_ASSERT_TRUE(ran.load());
    TEST_ASSERT(capturedTid != 0, "worker tid captured");

    const char* name = Sentinel::Detail::GetThreadTracker().GetThreadName(capturedTid);
    TEST_ASSERT(name && std::strcmp(name, "WorkerThread") == 0, "thread name set");

    std::printf("    worker TID: %u, name: %s\n",
                capturedTid, name ? name : "(null)");
    std::printf("\n");
}

// =====================================================================
//  Phase 3: Guard page allocator (non-crash test)
// =====================================================================
void TestGuardPage() {
    std::printf("--- GuardPage ---\n");

    // Allocate with guard pages
    void* p = Sentinel::Detail::GuardAlloc(64);
    TEST_ASSERT(p != nullptr, "GuardAlloc returned non-null");

    // Write to the allocated region — should not crash
    std::memset(p, 0xAA, 64);
    TEST_ASSERT(static_cast<unsigned char*>(p)[0] == 0xAA, "write ok");
    TEST_ASSERT(static_cast<unsigned char*>(p)[63] == 0xAA, "last byte ok");

    // Free
    Sentinel::Detail::GuardFree(p);
    // If we got here, no crash
    TEST_ASSERT_TRUE(true);

    // Verify page size is sensible
    size_t ps = Sentinel::Detail::GuardPageSize();
    TEST_ASSERT(ps >= 4096, "page size >= 4096");
    std::printf("    page size: %zu\n", ps);

    std::printf("\n");
}

// =====================================================================
//  Phase 3: Watchdog API smoke test
// =====================================================================
void TestWatchdog() {
    std::printf("--- Watchdog ---\n");

    // Start watchdog with a very long timeout (won't trigger)
    Sentinel::Detail::GetWatchdog().Start(60000);

    // Monitor current thread
    Sentinel::Detail::GetWatchdog().Monitor(Sentinel::Detail::GetCurrentThreadID());

    // Beat a few times
    Sentinel::Detail::Watchdog::Beat();
    Sentinel::Detail::Watchdog::Beat();

    // Stop
    Sentinel::Detail::GetWatchdog().Stop();

    // If no crash/hang, test passes
    TEST_ASSERT_TRUE(true);

    std::printf("\n");
}

// =====================================================================
//  Event Store
// =====================================================================
void TestEventStore() {
    std::printf("--- EventStore ---\n");

    auto& store = Sentinel::Detail::GetEventStore();
    uint64_t before = store.TotalEvents();

    // Push some events
    store.Push(Sentinel::Detail::EventType::Alloc, (void*)0x1234, 100);
    store.Push(Sentinel::Detail::EventType::Free, (void*)0x1234, 0);
    store.Push(Sentinel::Detail::EventType::Checkpoint, nullptr, 0, "test_checkpoint");

    TEST_ASSERT(store.TotalEvents() >= before + 3, "events pushed");

    // Read recent
    Sentinel::Detail::Event buf[10];
    int count = store.ReadRecent(buf, 10);
    TEST_ASSERT(count >= 3, "can read recent");
    TEST_ASSERT(buf[0].type == Sentinel::Detail::EventType::Checkpoint, "newest is checkpoint");
    TEST_ASSERT(std::strcmp(buf[0].message, "test_checkpoint") == 0, "checkpoint message");

    // Count by type
    int cpCount = store.CountByType(Sentinel::Detail::EventType::Checkpoint);
    TEST_ASSERT(cpCount >= 1, "checkpoint count");

    std::printf("    total events: %llu\n", (unsigned long long)store.TotalEvents());
    std::printf("\n");
}

// =====================================================================
//  SENTINEL_CHECKPOINT macro
// =====================================================================
void TestCheckpoint() {
    std::printf("--- Checkpoint ---\n");

    auto& store = Sentinel::Detail::GetEventStore();
    uint64_t before = store.TotalEvents();

    SENTINEL_CHECKPOINT("test_macro_1");
    SENTINEL_CHECKPOINT("test_macro_2");

    TEST_ASSERT(store.TotalEvents() >= before + 2, "CHECKPOINT macro works");

    Sentinel::Detail::Event buf[4];
    int count = store.ReadRecent(buf, 4);
    TEST_ASSERT(count >= 2, "can read checkpoints");
    TEST_ASSERT(buf[0].type == Sentinel::Detail::EventType::Checkpoint, "type is CP");
    TEST_ASSERT(std::strcmp(buf[0].message, "test_macro_2") == 0, "msg correct");

    std::printf("    SENTINEL_CHECKPOINT verified\n\n");
}

// =====================================================================
//  Byte tracking (enhanced AllocationTable stats)
// =====================================================================
void TestByteTracking() {
    std::printf("--- ByteTracking ---\n");

    auto& tbl = Sentinel::Detail::GetAllocTable();
    size_t bytesBefore = tbl.TotalAllocBytes();

    // Do a tracked allocation
    void* p = std::malloc(128);
    tbl.RecordAlloc(p, 128, false);

    TEST_ASSERT(tbl.TotalAllocBytes() >= bytesBefore + 128, "total bytes increased");
    TEST_ASSERT(tbl.AliveBytes() >= 128, "alive bytes >= 128");

    size_t alive = tbl.AliveBytes();
    tbl.RecordFree(p, false);
    TEST_ASSERT(tbl.AliveBytes() <= alive, "alive bytes decreased after free");
    TEST_ASSERT(tbl.TotalFreed() > 0, "total freed > 0");

    std::free(p);

    std::printf("    peak alive bytes: %zu\n", tbl.PeakAliveBytes());
    std::printf("    total alloc bytes: %zu\n", tbl.TotalAllocBytes());
    std::printf("\n");
}

// =====================================================================
//  Size Distribution
// =====================================================================
void TestSizeDistribution() {
    std::printf("--- SizeDistribution ---\n");

    auto& tbl = Sentinel::Detail::GetAllocTable();

    // Record some allocations of various sizes
    void* ptrs[4];
    size_t sizes[] = {8, 32, 128, 512};
    for (int i = 0; i < 4; ++i) {
        ptrs[i] = std::malloc(sizes[i]);
        tbl.RecordAlloc(ptrs[i], sizes[i], false);
    }

    size_t aliveDist[Sentinel::Detail::AllocationTable::kSizeBuckets];
    size_t allDist[Sentinel::Detail::AllocationTable::kSizeBuckets];
    tbl.GetSizeDistribution(aliveDist, allDist);

    TEST_ASSERT(aliveDist[0] >= 1, "bucket [1-16] has entries");
    TEST_ASSERT(allDist[1] >= 1,   "bucket [17-64] has entries");
    TEST_ASSERT(allDist[2] >= 1,   "bucket [65-256] has entries");
    TEST_ASSERT(allDist[3] >= 1,   "bucket [257-1K] has entries");

    // Clean up
    for (int i = 0; i < 4; ++i) {
        tbl.RecordFree(ptrs[i], false);
        std::free(ptrs[i]);
    }

    std::printf("    distribution verified across 4 buckets\n\n");
}

// =====================================================================
//  Per-Thread Stats
// =====================================================================
void TestPerThreadStats() {
    std::printf("--- PerThreadStats ---\n");

    auto& tbl = Sentinel::Detail::GetAllocTable();

    Sentinel::Detail::AllocationTable::ThreadStats ts[Sentinel::Detail::AllocationTable::kMaxThreadStats];
    int count = tbl.GetPerThreadStats(ts, Sentinel::Detail::AllocationTable::kMaxThreadStats);

    TEST_ASSERT(count >= 1, "at least one thread in stats");

    for (int i = 0; i < count; ++i) {
        std::printf("    TID %u: allocs=%zu frees=%zu alive=%zu bytes=%zu\n",
            ts[i].threadId, ts[i].allocs, ts[i].frees, ts[i].alive, ts[i].aliveBytes);
    }
    std::printf("\n");
}

// =====================================================================
//  Hex Dump utility
// =====================================================================
void TestHexDump() {
    std::printf("--- HexDump ---\n");

    char testData[64];
    std::memset(testData, 'A', sizeof(testData));
    testData[32] = '\0';

    char buf[2048];
    int len = Sentinel::Detail::HexDumpAround(testData + 32, buf, sizeof(buf), 1, 1);

    TEST_ASSERT(len > 50, "hex dump has content");
    TEST_ASSERT(std::strstr(buf, ">>>"), "hex dump has fault line");
    TEST_ASSERT(std::strstr(buf, "FAULT"), "hex dump has FAULT marker");
    TEST_ASSERT(std::strstr(buf, "41"), "hex dump shows 0x41 (A)");

    std::printf("    hex dump length: %d bytes\n\n", len);
}

// =====================================================================
//  Enhanced Report sections
// =====================================================================
void TestEnhancedReport() {
    std::printf("--- EnhancedReport ---\n");

    Sentinel::Detail::CrashInfo info;
    info.exceptionName  = "TEST_ENHANCED";
    info.exceptionCode  = 0xC0000005;
    info.faultAddress   = reinterpret_cast<void*>(static_cast<uintptr_t>(0xDEADBEEF));
    info.crashThreadId  = Sentinel::Detail::GetCurrentThreadID();
    info.diagnosis      = "TEST: Enhanced report check";
    info.crashTrace.Capture(0);

    static char buf[Sentinel::Detail::REPORT_BUF_SIZE];
    Sentinel::Detail::SafeWriter w(buf, sizeof(buf));
    Sentinel::Detail::GenerateTextReport(w, info);
    w.Terminate();

    // Verify new sections exist
    TEST_ASSERT(std::strstr(buf, "PER-THREAD ALLOCATION STATISTICS"), "has per-thread stats");
    TEST_ASSERT(std::strstr(buf, "ALLOCATION SIZE DISTRIBUTION"), "has size distribution");
    TEST_ASSERT(std::strstr(buf, "RECENT EVENT TIMELINE"), "has event timeline");
    TEST_ASSERT(std::strstr(buf, "Total bytes allocated"), "has total bytes");
    TEST_ASSERT(std::strstr(buf, "Peak alive bytes"), "has peak bytes");
    TEST_ASSERT(std::strstr(buf, "Total events recorded"), "has event count");

    std::printf("    enhanced report size: %zu bytes\n", w.Size());
    std::printf("\n");
}

// =====================================================================
//  main
// =====================================================================
int main() {
    // Smaller table for testing
    Sentinel::Config cfg;
    cfg.tableCapacity = 4096;
    cfg.mode          = Sentinel::TrackingMode::Full;
    cfg.verbose       = false;
    Sentinel::Configure(cfg);

    std::printf("=========================================\n");
    std::printf("  Sentinel Unit Tests (Full Suite)\n");
    std::printf("=========================================\n\n");

    // Phase 1
    TestSafeWriter();
    TestStackTrace();
    TestAllocTracking();
    TestThreadTracking();
    TestCrossThreadAnalysis();
    TestReportGeneration();

    // Phase 2
    TestDotReport();
    TestJsonReport();
    TestPerformanceModes();
    TestSentinelThread();

    // Phase 3
    TestGuardPage();
    TestWatchdog();

    // Enhanced
    TestEventStore();
    TestCheckpoint();
    TestByteTracking();
    TestSizeDistribution();
    TestPerThreadStats();
    TestHexDump();
    TestEnhancedReport();

    SentinelTest::PrintSummary();
    std::remove("_test_sentinel_report.txt");
    return SentinelTest::gFailCount > 0 ? 1 : 0;
}

