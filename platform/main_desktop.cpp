/* ============================================================================
 * Basicengine - desktop entry point (Windows / Linux / other UNIX)
 * ----------------------------------------------------------------------------
 * Provides:
 *   - Public C entry points (Rule 2): be_version_string / be_engine_init /
 *     be_engine_step / be_engine_shutdown.
 *   - An opt-in headless smoke-test main() with a fixed-timestep loop and
 *     graceful SIGINT/SIGTERM shutdown.
 *
 * This file is headless: no windowing or OS input pump lives here. Consumers
 * that own a window (GLFW / SDL / Win32 / X11) link against this file, call
 * be_engine_init() at startup, feed input into the be::input::* accumulators
 * from their own window callbacks, then call be_engine_step(dt) once per
 * frame. The step function advances render + input frames; interleaving game
 * logic between input-setters and step is up to the consumer.
 *
 * The smoke-test main() below runs headless (null GfxBackend via
 * Renderer::init when GL headers are absent) and exits on SIGINT/SIGTERM.
 *
 * main() gating:
 *   - BE_BUILD_SHARED=ON (the default): the library is a .so/.dll/.dylib and
 *     main() is excluded so the library exports only the C API (no `main`
 *     symbol pollutes the shared object's symbol table). Consumers provide
 *     their own main().
 *   - A smoke-test executable can build this file with BE_BUILD_SMOKE_TEST
 *     defined (or build statically) to compile the smoke-test main().
 *
 * NOTE: The SIGINT/SIGTERM/SIGBREAK handlers and the fixed-timestep smoke loop
 * below are only active when main() is compiled and executed. Consumers that
 * link the library and provide their own main() must install their own signal
 * handling.
 * ========================================================================== */

#include "platform/export.h"
#include "be/rendering/renderer.hpp"
#include "be/input/keyboard_mouse.hpp"
#include "be/input/touch_gamepad.hpp"
#include "be/input/action_map.hpp"
#include "be/input/window.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

namespace {

std::atomic<bool> g_shutdownRequested{false};

struct DesktopEngineState {
    be::rendering::Renderer   renderer;
    be::input::KeyboardMouse  keyboardMouse;
    be::input::TouchGamepad   touchGamepad;
    be::input::ActionMap      actionMap;
    be::input::Window         window;
    bool initialized = false;
};

DesktopEngineState g_state;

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

BE_API int be_engine_init(int argc, char** argv) {
    (void)argc; (void)argv;
    if (g_state.initialized) return 0;

    if (!g_state.renderer.init()) {
        std::fprintf(stderr, "Basicengine: Renderer::init() failed\n");
        return 1;
    }

    be::input::WindowDesc desc;
    desc.title  = "Basicengine";
    desc.width  = 0;
    desc.height = 0;
    g_state.window.setDesc(desc);

    g_state.initialized = true;
    std::fprintf(stdout, "Basicengine %s initialized (backend: %s)\n",
                 BE_VERSION_STRING, g_state.renderer.backend()->name());
    return 0;
}

BE_API void be_engine_step(float dt) {
    if (!g_state.initialized) return;

    g_state.window.onFrameBegin();

    // Refresh action bindings from this frame's accumulated input events
    // BEFORE endFrame() clears the per-frame edges.
    g_state.actionMap.update(g_state.keyboardMouse, g_state.touchGamepad, dt);

    g_state.renderer.beginFrame();
    g_state.renderer.clear();
    g_state.renderer.endFrame();
    g_state.renderer.present();

    g_state.keyboardMouse.endFrame();
    g_state.touchGamepad.endFrame(dt);
    g_state.actionMap.endFrame();

    g_state.window.onFrameEnd();
}

BE_API void be_engine_shutdown(void) {
    if (!g_state.initialized) return;

    g_state.renderer.shutdown();
    g_state.keyboardMouse.reset();
    g_state.touchGamepad.reset();
    g_state.actionMap.clearAll();
    g_state.initialized = false;
}

} // extern "C"

/* ============================================================================
 * Desktop main() — headless smoke-test loop
 * ----------------------------------------------------------------------------
 * Compiled only when building a smoke-test executable:
 *   - !defined(BE_BUILD_SHARED)  (static build), or
 *   - defined(BE_BUILD_SMOKE_TEST) (explicit opt-in).
 * The default shared build (BE_BUILD_SHARED=ON) excludes main() so the library
 * exports only the C API.
 * ========================================================================== */
#if !defined(BE_BUILD_SHARED) || defined(BE_BUILD_SMOKE_TEST)
int main(int argc, char** argv) {
    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);
#ifdef SIGBREAK
    std::signal(SIGBREAK, onSignal);
#endif

    if (be_engine_init(argc, argv) != 0) {
        return 1;
    }

    using clock = std::chrono::steady_clock;
    const double fixedDt     = 1.0 / 60.0;
    const auto   frameBudget = std::chrono::microseconds(16667);  // ~60 Hz

    auto   last        = clock::now();
    double accumulator = 0.0;

    while (!g_shutdownRequested.load(std::memory_order_relaxed)) {
        const auto frameStart = clock::now();

        double frameTime =
            std::chrono::duration<double>(frameStart - last).count();
        last = frameStart;

        if (frameTime > 0.25) frameTime = 0.25;   // spiral-of-death guard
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
#endif // !defined(BE_BUILD_SHARED) || defined(BE_BUILD_SMOKE_TEST)
