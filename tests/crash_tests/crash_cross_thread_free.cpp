// =========================================================================
//  Sentinel — Crash Test: Cross-thread free
//  Simulates the classic multi-threaded bug:
//    Thread A allocates an object.
//    Thread B frees it.
//    Thread A crashes (null-deref as proxy for use-after-free).
//
//  The crash report should contain:
//    - CROSS-THREAD OPERATIONS section showing the different alloc/free TIDs
//    - Thread stacks for ALL threads at crash time
//    - CleanupThread name in the report
// =========================================================================
#define SENTINEL_IMPLEMENTATION
#define SENTINEL_TRACKING_MODE SENTINEL_MODE_FULL
#include <sentinel/sentinel.hpp>

#include <thread>
#include <atomic>
#include <cstdio>

struct GameEntity {
    int   id;
    float health;
    char  name[32];
};

static std::atomic<bool> gEntityFreed{false};

void CleanupThreadFunc(GameEntity* entity) {
    Sentinel::SetThreadName("CleanupThread");

    // Wait a bit, then free the entity — on a DIFFERENT thread
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::printf("[CleanupThread] Freeing entity at %p\n",
                static_cast<void*>(entity));
    std::fflush(stdout);
    delete entity;
    gEntityFreed.store(true);
}

int main() {
    Sentinel::SetThreadName("MainThread");
    std::printf("[crash_cross_thread_free] Starting...\n");
    std::fflush(stdout);

    // MainThread allocates
    GameEntity* entity = new GameEntity{1, 100.0f, "Player"};
    std::printf("[MainThread] Allocated entity at %p\n",
                static_cast<void*>(entity));

    // CleanupThread frees it
    std::thread cleanup(CleanupThreadFunc, entity);

    while (!gEntityFreed.load())
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    cleanup.join();

    std::printf("[MainThread] Entity freed by CleanupThread, crashing...\n");
    std::fflush(stdout);

    // Null-deref as a reliable crash trigger.
    // Sentinel's report will still show the cross-thread alloc/free records
    // because they're logged in the "RECENT CROSS-THREAD OPERATIONS" section.
    volatile int* p = nullptr;
    *p = 42;   // CRASH

    return 1;
}
