/* ============================================================================
 * Basicengine - desktop entry point (Windows / Linux / other UNIX)
 * ----------------------------------------------------------------------------
 * Provides:
 *   - main() with a fixed-timestep loop and graceful SIGINT/SIGTERM shutdown.
 *   - Public C entry points (Rule 2): be_version_string / be_engine_init /
 *     be_engine_step / be_engine_shutdown.
 *
 * The consuming application may also link against this file and call
 * be_engine_init / be_engine_step / be_engine_shutdown directly, e.g. when
 * driving frames from its own windowing layer.
 *
 * Rule 1: this is a platform file, so standard-library headers (no OS/jni/
 * ObjC headers are included here) are used. The core does not see any of
 * this.
 * ========================================================================== */

#include "platform/export.h"
#include "be/rendering/gfx_backend.hpp"
#include "be/input/input_types.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

namespace {

std::atomic<bool> g_shutdownRequested{false};
be::rendering::GfxBackend* g_backend = nullptr;

void onSignal(int /*signum*/) {
    g_shutdownRequested.store(true, std::memory_order_relaxed);
}

} // namespace

/* ----------------------------------------------------------------------------
 * Public C entry points (Rule 2)
 * -------------------------------------------------------------------------- */
extern "C" {

BE_API const char* be_version_string(void) {
    return BE_VERSION_STRING;
}

/* Returns 0 on success, non-zero on failure. */
BE_API int be_engine_init(int argc, char** argv) {
    (void)argc; (void)argv;
    if (g_backend) return 0;  // already initialized

    g_backend = be::rendering::createGfxBackend();
    if (!g_backend) {
        std::fprintf(stderr, "Basicengine: failed to create graphics backend\n");
        return 1;
    }
    std::fprintf(stdout, "Basicengine %s initialized (backend: %s)\n",
                 BE_VERSION_STRING, g_backend->name());
    return 0;
}

BE_API void be_engine_step(float dt) {
    if (!g_backend) return;

    g_backend->clearColor(0.1f, 0.2f, 0.3f, 1.0f);
    be::rendering::ClearFlags flags;
    g_backend->clear(flags);
    g_backend->present();

    (void)dt;
}

BE_API void be_engine_shutdown(void) {
    if (g_backend) {
        delete g_backend;
        g_backend = nullptr;
    }
}

} // extern "C"

/* ============================================================================
 * Desktop main()
 * ----------------------------------------------------------------------------
 * Fixed-timestep loop at 60 Hz:
 *   - variable frame time is accumulated into fixed 1/60 s steps
 *   - the frame is padded with a sleep to cap at ~60 FPS
 *   - `accumulator` is capped at 0.25 s to avoid the "spiral of death"
 *   - SIGINT / SIGTERM (and SIGBREAK on Windows) set the shutdown flag
 * ========================================================================== */
int main(int argc, char** argv) {
    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);
#ifdef SIGBREAK
    std::signal(SIGBREAK, onSignal);  // Windows Ctrl+Break
#endif

    if (be_engine_init(argc, argv) != 0) {
        return 1;
    }

    using clock = std::chrono::steady_clock;
    const double      fixedDt    = 1.0 / 60.0;
    const auto        frameBudget = std::chrono::microseconds(16667);  // ~60 Hz

    auto   last        = clock::now();
    double accumulator = 0.0;

    while (!g_shutdownRequested.load(std::memory_order_relaxed)) {
        const auto frameStart = clock::now();

        double frameTime =
            std::chrono::duration<double>(frameStart - last).count();
        last = frameStart;

        if (frameTime > 0.25) frameTime = 0.25;  // spiral-of-death guard
        accumulator += frameTime;

        while (accumulator >= fixedDt) {
            be_engine_step(static_cast<float>(fixedDt));
            accumulator -= fixedDt;
        }

        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            clock::now() - frameStart);
        if (elapsed < frameBudget) {
            std::this_thread::sleep_for(frameBudget - elapsed);
        }
    }

    be_engine_shutdown();
    return 0;
}
