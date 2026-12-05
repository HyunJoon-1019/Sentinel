# Sentinel

> **Portfolio showcase repository** — public API, examples, crash tests and sample output.
> The implementation (`include/sentinel/detail/`) is not published, so this repository does not build on its own.
> Get in touch if you would like a code walkthrough.

**C++ Crash Forensics Library** — Header-only, zero-config crash analysis for Windows and macOS.

When your program crashes due to memory or thread issues, Sentinel automatically generates a detailed forensic report showing:
- **Which thread crashed** and why
- **The exact memory object** that caused the crash
- **Full allocation → free → crash lifecycle** with stack traces
- **All thread stacks** at the moment of crash (not just the crash thread)
- **Cross-thread violations** — when one thread frees memory another thread is still using

## Quick Start

```cpp
// main.cpp — one line is all you need
#define SENTINEL_IMPLEMENTATION
#include <sentinel/sentinel.hpp>

int main() {
    // Sentinel auto-initializes and monitors all allocations.
    // If a crash occurs, reports are generated automatically.
    // ...your code...
}
```

---

## What a report looks like

The excerpt below is real output from [`tests/crash_tests/crash_use_after_free.cpp`](tests/crash_tests/crash_use_after_free.cpp) — full file at [`docs/sample-report.txt`](docs/sample-report.txt).

```
******************************************************************************
  DIAGNOSIS:  USE-AFTER-FREE: Access to freed memory
  EXCEPTION:  EXCEPTION_ACCESS_VIOLATION (0xC0000005)
  THREAD:     "UAF-Tester" (TID 21032)
  FAULT ADDR: 0x0000020948C82FFC (READ)
******************************************************************************

[CRASH STACKTRACE]
      #6  0x00007FF72B5F3C29  main  at <repo>\tests\crash_tests\crash_use_after_free.cpp:32

[MEMORY HEX DUMP]
  Address: 0x0000020948C82FFC
   -32: 41 74 6F 6D 69 63 5F 73  74 6F 72 61 67 65 3C 65  |Atomic_storage<e|
   -16: 6E 75 6D 20 53 65 6E 74  69 6E 65 6C 3A 3A 44 65  |num Sentinel::De|
  >>> : 74 61 69 6C 3A 3A 41 6C  6C 6F 63 53 74 61 74 65  |tail::AllocState|  <-- FAULT
   +16: 2C 31 3E 3A 3A 6C 6F 61  64 00 00 00 3E 00 25 11  |,1>::load...>.%.|
```

The report pinpoints the **source line that crashed**, dumps memory around the fault address, and marks the faulting offset — not just a stack trace.

### Memory lifecycle graph

Sentinel also emits a Graphviz DOT graph ([`docs/memory-graph.dot`](docs/memory-graph.dot)). The same graph, transcribed:

```mermaid
flowchart TB
    A["ALLOC<br/>4 bytes @ 0x…C82FFC<br/>TID 21032 · UAF-Tester"]
    F["FREE<br/>TID 21032 · UAF-Tester<br/>lived 27µs"]
    C["CRASH<br/>EXCEPTION_ACCESS_VIOLATION<br/>USE-AFTER-FREE<br/>fault 0x…C82FFC"]
    A --> F
    F -- "dangling access" --> C
```

Render the real thing with [`tools/render_dot.bat`](tools/render_dot.bat) (requires Graphviz).

---

## Features

### Crash Detection
| Error Type | Detection | Accuracy |
|-----------|-----------|----------|
| Use-After-Free | fault address → freed AllocationRecord | ⭐⭐⭐⭐⭐ |
| Double Free | `operator delete` on already-freed record | ⭐⭐⭐⭐⭐ |
| NULL Deref | fault address < 0x10000 | ⭐⭐⭐⭐⭐ |
| Buffer Overflow | Guard page (immediate) or nearest-record heuristic | ⭐⭐⭐⭐ |
| Memory Leak | Process exit scan for alive allocations | ⭐⭐⭐⭐ |
| Stack Overflow | `EXCEPTION_STACK_OVERFLOW` detection | ⭐⭐⭐⭐ |
| Cross-Thread Free | alloc_thread ≠ free_thread analysis | ⭐⭐⭐⭐ |
| Deadlock | Watchdog heartbeat timeout | ⭐⭐⭐ |

### Report Formats
- **Text** (`sentinel_crash_report.txt`) — Human-readable with hex dumps, event timeline, per-thread stats
- **JSON** (`sentinel_crash_report.json`) — Machine-readable for CI/CD and dashboards
- **Graphviz DOT** (`sentinel_memory.dot`) — Visual memory lifecycle graph

### Performance Modes
| Mode | Stack Traces | Overhead |
|------|-------------|----------|
| `Off` | None | ~1.0x |
| `Lightweight` | None (addr/size/thread only) | ~1.1x |
| `Sampled` | Every N-th allocation | ~2-5x |
| `Full` | Every allocation | ~20-50x |

## Configuration

```cpp
Sentinel::Config cfg;
cfg.mode             = Sentinel::TrackingMode::Full;
cfg.reportDir        = "./crash_reports";
cfg.enableGuardPages = true;   // Immediate overflow detection
cfg.watchdogTimeoutMs = 30000; // 30s deadlock detection
cfg.generateDot      = true;
cfg.generateJson     = true;
Sentinel::Init(cfg);
```

## API

```cpp
// Thread naming (shows in crash reports)
Sentinel::SetThreadName("WorkerThread-1");

// Auto-naming thread wrapper
Sentinel::Thread worker("Physics", [&]() { /* ... */ });

// User checkpoints (recorded in event timeline)
SENTINEL_CHECKPOINT("entering critical section");

// Watchdog (deadlock detection)
Sentinel::StartWatchdog(30000);
Sentinel::MonitorThread();
Sentinel::Heartbeat();
```

Full public API: [`include/sentinel/sentinel.hpp`](include/sentinel/sentinel.hpp)

---

## Tests

Each crash type has a dedicated executable that deliberately triggers the fault, then the runner verifies that Sentinel produced the expected diagnosis.

```
=== Building Sentinel ===
  Build OK

=== Unit Tests ===
  [PASS] test_main (unit tests)

=== Crash Tests ===
  [PASS] crash_null_deref
  [PASS] crash_cross_thread_free
  [PASS] crash_buffer_overflow
  [PASS] crash_double_free
  [PASS] crash_stack_overflow
  [PASS] crash_use_after_free

=== Summary ===
  Total: 7  Passed: 7  Failed: 0
```

```bash
powershell -ExecutionPolicy Bypass -File run_tests.ps1
```

---

## Project Structure

```
Sentinel/
├── include/sentinel/
│   ├── sentinel.hpp                    # Public API            ← published
│   └── detail/                         # Implementation        ← not published
│       ├── platform.hpp                #   OS abstraction + hex dump
│       ├── config.hpp                  #   Config + TrackingMode
│       ├── safe_writer.hpp             #   Async-signal-safe writer
│       ├── stack_trace.hpp             #   Stack capture + symbol resolution
│       ├── allocation_table.hpp        #   Lock-free tracking table
│       ├── thread_tracker.hpp          #   Thread registry
│       ├── thread_dumper.hpp           #   All-thread stack dump
│       ├── cross_thread_analyzer.hpp   #   Cross-thread violation detection
│       ├── event_store.hpp             #   Ring buffer event timeline
│       ├── report_text.hpp             #   Enhanced text report
│       ├── report_dot.hpp              #   Graphviz DOT with swim lanes
│       ├── report_json.hpp             #   Full JSON report
│       ├── guard_page.hpp              #   OS page protection
│       ├── watchdog.hpp                #   Deadlock watchdog
│       └── crash_handler.hpp           #   SEH / signal handler
├── tests/crash_tests/                  # One executable per crash type
├── examples/
├── docs/                               # Sample report output
└── tools/
```

Design notes worth calling out:

- **Async-signal-safe writing** — a crash handler cannot call `malloc` or `printf`. `safe_writer.hpp` exists because report generation runs *inside* the exception handler.
- **Lock-free allocation table** — tracking every `new`/`delete` on a mutex would serialize the whole program. The table is lock-free so overhead stays near 1.1x in `Lightweight` mode.
- **Guard pages** — buffer overflows are caught at the moment of the write, not inferred afterwards, by placing an unmapped OS page right after the allocation.

## Build

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Debug
```

## License

See [LICENSE](LICENSE) — source-available for review, not licensed for use.
