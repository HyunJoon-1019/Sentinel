// =========================================================================
//  Sentinel -- Basic Usage Example
//  Demonstrates the simplest way to use Sentinel in your project.
// =========================================================================

// Step 1: In exactly ONE .cpp file, define SENTINEL_IMPLEMENTATION
#define SENTINEL_IMPLEMENTATION
#include <sentinel/sentinel.hpp>

#include <cstdio>

int main() {
    // Step 2 (optional): Configure Sentinel
    Sentinel::Config cfg;
    cfg.mode         = Sentinel::TrackingMode::Sampled; // Good default
    cfg.reportDir    = "./sentinel_reports";             // Report output directory
    cfg.verbose      = true;                            // Print init message
    Sentinel::Init(cfg);

    // Step 3 (optional): Name your threads for better crash reports
    Sentinel::SetThreadName("MainThread");

    // Step 4 (optional): Use checkpoints to mark important code paths
    SENTINEL_CHECKPOINT("application startup");

    // Normal application code -- Sentinel tracks all allocations automatically
    std::printf("Allocating some memory...\n");
    int* data = new int[100];
    for (int i = 0; i < 100; ++i) data[i] = i * i;

    SENTINEL_CHECKPOINT("data initialized");

    std::printf("Sum = %d\n", data[0] + data[99]);

    delete[] data;

    SENTINEL_CHECKPOINT("cleanup done");
    std::printf("Done! No crash = no report generated.\n");

    // If a crash occurs at any point, Sentinel automatically generates:
    //   ./sentinel_reports/sentinel_crash_report.txt  (human-readable)
    //   ./sentinel_reports/sentinel_crash_report.json (machine-readable)
    //   ./sentinel_reports/sentinel_memory.dot        (Graphviz graph)

    return 0;
}
