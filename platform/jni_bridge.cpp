/* ============================================================================
 * Basicengine - Android JNI bridge
 * ----------------------------------------------------------------------------
 * Entire body is wrapped in #ifdef __ANDROID__, so this translation unit is
 * effectively empty on other platforms (CMake already excludes it there).
 *
 * Provides:
 *   - Public C entry points: be_version_string / be_engine_init /
 *     be_engine_step / be_engine_shutdown (Rule 2).
 *   - JNI methods under Java_com_basicengine_NativeBridge_*:
 *       nativeInit()              - create backend
 *       nativeSurfaceChanged(w,h) - resize viewport
 *       nativeStep(dtSeconds)     - drive one frame
 *       nativeTouchEvent(...)     - touch input -> core/input_library
 *       nativeDestroy()           - tear down
 *
 * Logging: __android_log_print (logcat). If <android/log.h> is unavailable
 * (unusual, but guards against custom NDK setups), falls back to stderr.
 *
 * Java side contract (example):
 *   package com.basicengine;
 *   public class NativeBridge {
 *       static native void nativeInit();
 *       static native void nativeSurfaceChanged(int width, int height);
 *       static native void nativeStep(float dtSeconds);
 *       static native void nativeTouchEvent(int action, int pointerId,
 *                                           float x, float y);
 *       static native void nativeDestroy();
 *   }
 *
 * Touch `action` values (caller splits MotionEvent into per-pointer events):
 *   0 = DOWN, 1 = UP, 2 = MOVE, 3 = CANCEL
 * ========================================================================== */

#ifdef __ANDROID__

#include <jni.h>

/* ---- Logging: logcat with stderr fallback -------------------------------- */
#if __has_include(<android/log.h>)
#  include <android/log.h>
#  define BE_LOG_TAG "Basicengine"
#  define BE_LOGI(fmt, ...) __android_log_print(ANDROID_LOG_INFO,  BE_LOG_TAG, fmt, ##__VA_ARGS__)
#  define BE_LOGW(fmt, ...) __android_log_print(ANDROID_LOG_WARN,  BE_LOG_TAG, fmt, ##__VA_ARGS__)
#  define BE_LOGE(fmt, ...) __android_log_print(ANDROID_LOG_ERROR, BE_LOG_TAG, fmt, ##__VA_ARGS__)
#else
#  include <cstdio>
#  define BE_LOGI(fmt, ...) std::fprintf(stderr, "[I] " fmt "\n", ##__VA_ARGS__)
#  define BE_LOGW(fmt, ...) std::fprintf(stderr, "[W] " fmt "\n", ##__VA_ARGS__)
#  define BE_LOGE(fmt, ...) std::fprintf(stderr, "[E] " fmt "\n", ##__VA_ARGS__)
#endif

#include "platform/export.h"
#include "be/rendering/gfx_backend.hpp"
#include "be/input/input_types.hpp"

#include <cstdint>

namespace {

/* ----------------------------------------------------------------------------
 * Minimal per-platform state. Touch state is kept here so the JNI layer can
 * coalesce per-pointer events; when the input_library API is wired in, this
 * state is pushed through be::input::TouchGamepad (or equivalent).
 * -------------------------------------------------------------------------- */
struct AndroidEngineState {
    be::rendering::GfxBackend* backend = nullptr;
    bool initialized = false;
    int  width  = 0;
    int  height = 0;

    struct TouchSlot {
        bool    active    = false;
        int32_t pointerId = -1;
        float   x = 0.0f;
        float   y = 0.0f;
    };
    TouchSlot touches[be::input::BE_MAX_TOUCH_POINTS];
};

AndroidEngineState g_state;

/* Find (or allocate) a touch slot for the given pointerId.
 * Returns -1 when no free slot exists (or an existing slot can't be found
 * for a MOVE/UP/CANCEL). */
int findOrAllocTouchSlot(int32_t pointerId, int action) {
    for (int i = 0; i < be::input::BE_MAX_TOUCH_POINTS; ++i) {
        if (g_state.touches[i].active &&
            g_state.touches[i].pointerId == pointerId) {
            return i;
        }
    }
    if (action != 0) return -1;  // only DOWN may allocate a new slot
    for (int i = 0; i < be::input::BE_MAX_TOUCH_POINTS; ++i) {
        if (!g_state.touches[i].active) {
            g_state.touches[i].pointerId = pointerId;
            return i;
        }
    }
    return -1;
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
    if (g_state.initialized) return 0;

    g_state.backend = be::rendering::createGfxBackend();
    if (!g_state.backend) {
        BE_LOGE("createGfxBackend() returned null");
        return 1;
    }
    g_state.initialized = true;
    BE_LOGI("Basicengine %s initialized (backend: %s)",
            BE_VERSION_STRING, g_state.backend->name());
    return 0;
}

BE_API void be_engine_step(float dt) {
    if (!g_state.backend) return;

    g_state.backend->clearColor(0.1f, 0.2f, 0.3f, 1.0f);
    be::rendering::ClearFlags flags;
    g_state.backend->clear(flags);
    g_state.backend->present();

    /* In a full integration, `g_state.touches[]` would be pushed into
     * core/input_library here (edge-triggered "pressed"/"released" state is
     * derived from the previous frame). */
    (void)dt;
}

BE_API void be_engine_shutdown(void) {
    if (g_state.backend) {
        delete g_state.backend;
        g_state.backend = nullptr;
    }
    g_state.initialized = false;
    g_state.width  = 0;
    g_state.height = 0;
    for (auto& t : g_state.touches) {
        t.active    = false;
        t.pointerId = -1;
    }
}

} // extern "C"

/* ----------------------------------------------------------------------------
 * JNI methods. Names follow the standard Java_<package>_<Class>_<method>
 * convention; adjust the package/class segment if the Java side differs.
 * -------------------------------------------------------------------------- */
extern "C" {

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeInit(JNIEnv* env, jclass /*clazz*/) {
    (void)env;
    be_engine_init(0, nullptr);
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeSurfaceChanged(
        JNIEnv* env, jclass /*clazz*/, jint width, jint height) {
    (void)env;
    g_state.width  = static_cast<int>(width);
    g_state.height = static_cast<int>(height);
    if (g_state.backend) {
        g_state.backend->setViewport(0, 0, g_state.width, g_state.height);
    }
    BE_LOGI("Surface changed: %dx%d", g_state.width, g_state.height);
    /* If this project later links EGL directly (rather than delegating it to
     * the app), the EGL surface would be created/recreated here. */
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeStep(
        JNIEnv* env, jclass /*clazz*/, jfloat dt) {
    (void)env;
    be_engine_step(static_cast<float>(dt));
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeTouchEvent(
        JNIEnv* env, jclass /*clazz*/,
        jint action, jint pointerId, jfloat x, jfloat y) {
    (void)env;
    const int slot = findOrAllocTouchSlot(pointerId, action);
    if (slot < 0) return;

    switch (action) {
        case 0: /* DOWN */
            g_state.touches[slot].active = true;
            g_state.touches[slot].x = static_cast<float>(x);
            g_state.touches[slot].y = static_cast<float>(y);
            break;
        case 2: /* MOVE */
            g_state.touches[slot].x = static_cast<float>(x);
            g_state.touches[slot].y = static_cast<float>(y);
            break;
        case 1: /* UP */
        case 3: /* CANCEL */
            g_state.touches[slot].active    = false;
            g_state.touches[slot].pointerId = -1;
            break;
        default:
            break;
    }

    /* TODO: forward to be::input::TouchGamepad once the input_library API is
     * wired in. Slot indices map 1:1 to the active pointer set, which is the
     * same representation the input library expects. */
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeDestroy(JNIEnv* env, jclass /*clazz*/) {
    (void)env;
    be_engine_shutdown();
}

} // extern "C"

#endif // __ANDROID__
