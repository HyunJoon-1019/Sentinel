// =========================================================================
//  Sentinel -- Multi-Thread Demo
//  Shows how Sentinel tracks cross-thread memory operations and provides
//  detailed diagnostics when things go wrong.
// =========================================================================

#define SENTINEL_IMPLEMENTATION
#include <sentinel/sentinel.hpp>

#include <cstdio>
#include <vector>

struct GameEntity {
    int id;
    float x, y, z;
    char name[32];
};

int main() {
    Sentinel::Config cfg;
    cfg.mode      = Sentinel::TrackingMode::Full;
    cfg.reportDir = "./sentinel_reports";
    cfg.verbose   = true;
    Sentinel::Init(cfg);
    Sentinel::SetThreadName("MainThread");

    std::printf("=== Multi-Thread Demo ===\n\n");

    // Allocate some entities on the main thread
    std::vector<GameEntity*> entities;
    for (int i = 0; i < 5; ++i) {
        GameEntity* e = new GameEntity;
        e->id = i;
        e->x = e->y = e->z = 0.0f;
        std::snprintf(e->name, sizeof(e->name), "Entity_%d", i);
        entities.push_back(e);
        std::printf("[Main] Created %s at %p\n", e->name, static_cast<void*>(e));
    }

    SENTINEL_CHECKPOINT("entities created");

    // Simulate workers processing entities
    Sentinel::Thread worker1("Worker-Physics", [&]() {
        for (auto* e : entities) {
            SENTINEL_CHECKPOINT("physics update");
            e->x += 1.0f;
            e->y += 0.5f;
        }
        std::printf("[Worker-Physics] Physics update done.\n");
    });

    Sentinel::Thread worker2("Worker-Render", [&]() {
        for (auto* e : entities) {
            SENTINEL_CHECKPOINT("render");
            std::printf("[Worker-Render] Drawing %s at (%.1f, %.1f, %.1f)\n",
                        e->name, e->x, e->y, e->z);
        }
    });

    worker1.Join();
    worker2.Join();

    SENTINEL_CHECKPOINT("workers done");

    // Clean up -- note: in a buggy program, a worker might still be using these!
    for (auto* e : entities) {
        std::printf("[Main] Deleting %s\n", e->name);
        delete e;
    }

    SENTINEL_CHECKPOINT("cleanup complete");
    std::printf("\n=== Demo complete. No crash occurred. ===\n");

    return 0;
}
