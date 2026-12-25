/* ============================================================================
 * Basicengine - Android JNI bridge
 * ----------------------------------------------------------------------------
 * Entire body is wrapped in #ifdef __ANDROID__; CMake excludes this file on
 * other platforms anyway.
 *
 * Routes:
 *   - Touch  -> be::input::TouchGamepad::touchDown/touchMove/touchUp/touchCancel
 *   - Size   -> be::input::Window::notifySurfaceCreated + notifyResize,
 *               be::rendering::Renderer::setViewport
 *   - Frame  -> be::rendering::Renderer::beginFrame/clear/endFrame/present
 *               + input frame advance (KeyboardMouse/TouchGamepad/ActionMap)
 *
 * Java contract:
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
 *   nativeStep must be called from GLSurfaceView.Renderer.onDrawFrame() (or another
 *   callback where the EGL context is current on the calling thread).
 *
 * `action` values (per-pointer, as dispatched by MotionEvent's actionMasked):
 *   0 = DOWN   1 = UP   2 = MOVE   3 = CANCEL   5 = POINTER_DOWN   6 = POINTER_UP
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
#include "be/rendering/renderer.hpp"
#include "be/input/keyboard_mouse.hpp"
#include "be/input/touch_gamepad.hpp"
#include "be/input/action_map.hpp"
#include "be/input/window.hpp"

#include <cstdint>

namespace {

struct AndroidEngineState {
    be::rendering::Renderer   renderer;
    be::input::KeyboardMouse  keyboardMouse;
    be::input::TouchGamepad   touchGamepad;
    be::input::ActionMap      actionMap;
    be::input::Window         window;
    bool initialized = false;
};

AndroidEngineState g_state;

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
        BE_LOGE("Renderer::init() failed");
        return 1;
    }

    be::input::WindowDesc desc;
    desc.title  = "Basicengine";
    desc.width  = 0;
    desc.height = 0;
    g_state.window.setDesc(desc);

    g_state.initialized = true;
    BE_LOGI("Basicengine %s initialized (backend: %s)",
            BE_VERSION_STRING, g_state.renderer.backend()->name());
    return 0;
}

/* NOTE (contract):
 *   be_engine_step() issues GL commands via the renderer. The caller MUST ensure
 *   the EGL context is current on the calling thread before invoking it.
 *   On Android, call nativeStep() from GLSurfaceView.Renderer.onDrawFrame() —
 *   that callback guarantees a current EGL context on the render thread.
 *   Calling it from other threads is undefined behaviour.
 */
BE_API void be_engine_step(float dt) {
    if (!g_state.initialized) return;

    g_state.window.onFrameBegin();

    // Update input state + action bindings from this frame's accumulated events.
    g_state.actionMap.update(g_state.keyboardMouse, g_state.touchGamepad, dt);

    /* ---- Render ---------------------------------------------------------- */
    g_state.renderer.beginFrame();
    g_state.renderer.clear();
    g_state.renderer.endFrame();
    g_state.renderer.present();

    /* ---- Advance input frames ------------------------------------------- */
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

/* ----------------------------------------------------------------------------
 * JNI methods
 * -------------------------------------------------------------------------- */
extern "C" {

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeInit(JNIEnv* /*env*/, jclass /*clazz*/) {
    be_engine_init(0, nullptr);
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeSurfaceChanged(
        JNIEnv* /*env*/, jclass /*clazz*/, jint width, jint height) {
    g_state.window.notifySurfaceCreated();
    g_state.window.notifyResize(static_cast<int>(width),
                                static_cast<int>(height));
    g_state.renderer.setViewport(0, 0,
                                 static_cast<int>(width),
                                 static_cast<int>(height));
    BE_LOGI("Surface changed: %dx%d", static_cast<int>(width),
                                      static_cast<int>(height));
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeStep(
        JNIEnv* /*env*/, jclass /*clazz*/, jfloat dt) {
    be_engine_step(static_cast<float>(dt));
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeTouchEvent(
        JNIEnv* /*env*/, jclass /*clazz*/,
        jint action, jint pointerId, jfloat x, jfloat y) {
    switch (action) {
        case 0:  /* ACTION_DOWN */
        case 5:  /* ACTION_POINTER_DOWN */
            g_state.touchGamepad.touchDown(pointerId, x, y);
            break;
        case 1:  /* ACTION_UP */
        case 6:  /* ACTION_POINTER_UP */
            g_state.touchGamepad.touchUp(pointerId);
            break;
        case 2:  /* ACTION_MOVE */
            g_state.touchGamepad.touchMove(pointerId, x, y);
            break;
        case 3:  /* ACTION_CANCEL */
            g_state.touchGamepad.touchCancel(pointerId);
            break;
        default:
            break;
    }
}

JNIEXPORT BE_API void JNICALL
Java_com_basicengine_NativeBridge_nativeDestroy(JNIEnv* /*env*/, jclass /*clazz*/) {
    be_engine_shutdown();
}

} // extern "C"

#endif // __ANDROID__
