/* ============================================================================
 * Basicengine - Apple (iOS / macOS) lifecycle glue
 * ----------------------------------------------------------------------------
 * Objective-C++ file. Provides:
 *   - Public C entry points: be_version_string / be_engine_init /
 *     be_engine_step / be_engine_shutdown (Rule 2).
 *   - be_apple_attach_view(void*) / be_apple_detach_view()   — lifecycle
 *   - be_apple_resize(w, h)                                  — layout
 *   - be_apple_touch(action, pointerId, x, y)                — iOS touch
 *   - be_apple_key(keyCode, down)                            — macOS key
 *   - be_apple_mouse_move / be_apple_mouse_button / be_apple_mouse_scroll
 *   - be_apple_focus(bool)                                   — focus change
 *
 * Input routing:
 *   touch  -> TouchGamepad::touchDown/touchMove/touchUp/touchCancel
 *   key    -> KeyboardMouse::setKeyState(Key, down)   (with macOS keycode
 *             -> Key mapping, Key::Unknown for unmapped keys)
 *   mouse  -> KeyboardMouse::setMousePos / setMouseButton / addScroll
 *   resize -> Window::notifyResize + Renderer::setViewport
 *
 * Frame driving: a CADisplayLink (iOS) / NSTimer at 60 Hz (macOS) that calls
 * be_engine_step(dt). If the consuming app prefers to own the loop, it can
 * call be_engine_step directly from its own timer and skip
 * be_apple_attach_view's display-link installation by not calling it — but
 * the helper is safe to leave installed; it just short-circuits when no view
 * is attached.
 *
 * ----------------------------------------------------------------------------
 * IMPORTANT: GL CONTEXT REQUIREMENT FOR THE DISPLAY-LINK / TIMER CALLBACKS
 * ----------------------------------------------------------------------------
 * be_engine_step issues GL commands. The CADisplayLink (iOS) / NSTimer (macOS)
 * callbacks below fire on the main run loop, which does NOT guarantee that a
 * GL/GLES context is current at that time:
 *   - iOS:  Without an active GLKView/GLKViewController or an explicit
 *           [EAGLContext setCurrentContext:ctx], GL calls do nothing (or
 *           error). Prefer driving rendering from GLKViewController's
 *           drawInRect (which makes the context current for you), OR call
 *           [EAGLContext setCurrentContext:ctx] inside onTick before
 *           be_engine_step.
 *   - macOS: NSOpenGLContext may not be current on the main run loop outside
 *           drawRect. Prefer driving rendering from NSOpenGLView's drawRect,
 *           OR call [ctx makeCurrentContext] inside onTick before
 *           be_engine_step.
 * If you use the built-in CADisplayLink/NSTimer, YOU MUST ensure the context
 * is current before be_engine_step runs.
 *
 * ----------------------------------------------------------------------------
 * IMPORTANT: renderer.present() AND THE PRESENT HOOK
 * ----------------------------------------------------------------------------
 * be_engine_step ends by calling renderer.present(), which invokes the
 * backend's present hook (installed via GfxBackend::setPresentHook). On Apple
 * platforms this is a NO-OP unless the application installs a present hook on
 * the backend — nothing in this file installs one. The application must
 * either:
 *   - Call [EAGLContext presentRenderbuffer:GL_RENDERBUFFER] (iOS) /
 *     [NSOpenGLContext flushBuffer] (macOS) immediately AFTER be_engine_step
 *     returns, or
 *   - Install a present hook on the backend so renderer.present() performs the
 *     swap/present.
 * ========================================================================== */

#import <Foundation/Foundation.h>
#import <TargetConditionals.h>

#if TARGET_OS_IPHONE
#  import <UIKit/UIKit.h>
#  import <QuartzCore/QuartzCore.h>
#else
#  import <Cocoa/Cocoa.h>
#  import <QuartzCore/QuartzCore.h>
#endif

#include "platform/export.h"
#include "be/rendering/renderer.hpp"
#include "be/input/keyboard_mouse.hpp"
#include "be/input/touch_gamepad.hpp"
#include "be/input/action_map.hpp"
#include "be/input/window.hpp"

#include <cstdint>
#include <cstdio>

namespace {

struct AppleEngineState {
    be::rendering::Renderer   renderer;
    be::input::KeyboardMouse  keyboardMouse;
    be::input::TouchGamepad   touchGamepad;
    be::input::ActionMap      actionMap;
    be::input::Window         window;
    bool initialized   = false;
    void* platformView = nullptr;   // UIView* / NSView* (not owned)
};

AppleEngineState g_state;

/* Map a macOS virtual keycode (kVK_*) to be::input::Key. Unknown values map
 * to Key::Unknown so callers can ignore them. This is intentionally minimal:
 * letters, top-row digits, and the common special keys. Add more cases as
 * needed; the Key enum is dense so any value is legal. */
be::input::Key mapMacKeyCode(unsigned short keyCode) {
    using be::input::Key;
    switch (keyCode) {
        // Letters (ANSI layout)
        case 0:  return Key::A;   case 11: return Key::B;
        case 8:  return Key::C;   case 2:  return Key::D;
        case 14: return Key::E;   case 3:  return Key::F;
        case 5:  return Key::G;   case 4:  return Key::H;
        case 34: return Key::I;   case 38: return Key::J;
        case 40: return Key::K;   case 37: return Key::L;
        case 46: return Key::M;   case 45: return Key::N;
        case 31: return Key::O;   case 35: return Key::P;
        case 12: return Key::Q;   case 15: return Key::R;
        case 1:  return Key::S;   case 17: return Key::T;
        case 32: return Key::U;   case 9:  return Key::V;
        case 13: return Key::W;   case 7:  return Key::X;
        case 16: return Key::Y;   case 6:  return Key::Z;
        // Digits
        case 29: return Key::Num0; case 18: return Key::Num1;
        case 19: return Key::Num2; case 20: return Key::Num3;
        case 21: return Key::Num4; case 23: return Key::Num5;
        case 22: return Key::Num6; case 26: return Key::Num7;
        case 28: return Key::Num8; case 25: return Key::Num9;
        // Special
        case 36:  return Key::Enter;
        case 48:  return Key::Tab;
        case 49:  return Key::Space;
        case 51:  return Key::Backspace;
        case 53:  return Key::Escape;
        case 123: return Key::Left;
        case 124: return Key::Right;
        case 125: return Key::Down;
        case 126: return Key::Up;
        default:  return Key::Unknown;
    }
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

    // Update action bindings from this frame's accumulated input events.
    // ActionMap only refreshes its state inside update(); endFrame() merely
    // clears the pressed/released edges.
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
    g_state.platformView = nullptr;
    g_state.initialized  = false;
}

/* ---- Input entry points ------------------------------------------------- */

/* Touch: action 0=DOWN 1=UP 2=MOVE 3=CANCEL. x/y in view points. */
BE_API void be_apple_touch(int32_t action, int32_t pointerId,
                           float x, float y) {
    switch (action) {
        case 0:  g_state.touchGamepad.touchDown(pointerId, x, y); break;
        case 1:  g_state.touchGamepad.touchUp(pointerId);         break;
        case 2:  g_state.touchGamepad.touchMove(pointerId, x, y); break;
        case 3:  g_state.touchGamepad.touchCancel(pointerId);     break;
        default: break;
    }
}

/* Key: macOS virtual keycode (from NSEvent.keyCode). Ignored if unmapped. */
BE_API void be_apple_key(int32_t keyCode, bool down) {
    const be::input::Key k = mapMacKeyCode(static_cast<unsigned short>(keyCode));
    if (k == be::input::Key::Unknown) return;
    g_state.keyboardMouse.setKeyState(k, down);
}

/* Mouse position (view points). Deltas are computed inside KeyboardMouse. */
BE_API void be_apple_mouse_move(float x, float y) {
    g_state.keyboardMouse.setMousePos(x, y);
}

/* Mouse button: 0=Left 1=Right 2=Middle (matches MouseButton enum order). */
BE_API void be_apple_mouse_button(int32_t button, bool down) {
    using be::input::MouseButton;
    MouseButton mb = MouseButton::Left;
    switch (button) {
        case 0: mb = MouseButton::Left;   break;
        case 1: mb = MouseButton::Right;  break;
        case 2: mb = MouseButton::Middle; break;
        default: return;
    }
    g_state.keyboardMouse.setMouseButton(mb, down);
}

BE_API void be_apple_mouse_scroll(float dx, float dy) {
    g_state.keyboardMouse.addScroll(dx, dy);
}

/* Window layout change (from layoutSubviews / setFrameSize). */
BE_API void be_apple_resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    g_state.window.notifyResize(width, height);
    g_state.renderer.setViewport(0, 0, width, height);
}

/* Focus change (windowDidResignKey / applicationWillResignActive). Dropping
 * stale input on focus loss avoids "stuck key" bugs. */
BE_API void be_apple_focus(bool focused) {
    g_state.window.notifyFocus(focused);
    if (!focused) {
        g_state.keyboardMouse.reset();
        g_state.touchGamepad.reset();
    }
}

} // extern "C"

/* ============================================================================
 * Display-link glue
 * -------------------------------------------------------------------------- */
#if TARGET_OS_IPHONE

@interface BEiOSDisplayLink : NSObject
@property (nonatomic, strong) CADisplayLink* link;
@property (nonatomic, assign) CFTimeInterval lastTimestamp;
@end

@implementation BEiOSDisplayLink
- (instancetype)init {
    self = [super init];
    if (self) {
        _lastTimestamp = CACurrentMediaTime();
        _link = [CADisplayLink displayLinkWithTarget:self
                                            selector:@selector(onTick:)];
        [_link addToRunLoop:[NSRunLoop mainRunLoop]
                    forMode:NSRunLoopCommonModes];
    }
    return self;
}
/* NOTE: be_engine_step issues GL commands. This callback fires on the main run
 * loop, which does NOT guarantee a current GL/GLES context.
 *   - iOS:  prefer to drive rendering from GLKViewController's drawInRect (which
 *           makes the context current for you), OR call
 *           [EAGLContext setCurrentContext:ctx] inside onTick before
 *           be_engine_step.
 * If you use the built-in CADisplayLink, YOU MUST ensure context-current before
 * be_engine_step runs. */
- (void)onTick:(CADisplayLink*)link {
    CFTimeInterval now = link.timestamp;
    float dt = static_cast<float>(now - self.lastTimestamp);
    self.lastTimestamp = now;
    if (dt > 0.1f) dt = 0.1f;
    be_engine_step(dt);
}
- (void)invalidate {
    [self.link invalidate];
    self.link = nil;
}
@end

static BEiOSDisplayLink* g_displayLink = nil;

extern "C" BE_API int be_apple_attach_view(void* platformView) {
    if (!platformView) return 1;
    UIView* view = (UIView*)platformView;
    g_state.platformView = platformView;

    /* view.bounds is in POINTS, but the GL/GLES framebuffer and the viewport
     * we hand to Renderer::setViewport must be in BACKING PIXELS. On Retina
     * displays the backing scale factor is 2x (or 3x on some iPhones); using
     * points would leave the viewport covering only the bottom-left quarter of
     * the framebuffer. Multiply by the backing scale. */
    const CGRect bounds = view.bounds;
    const CGFloat scale = view.window
        ? view.window.screen.scale
        : [UIScreen mainScreen].scale;
    be_apple_resize(static_cast<int>(bounds.size.width  * scale),
                    static_cast<int>(bounds.size.height * scale));

    g_state.window.notifySurfaceCreated();
    if (!g_displayLink) {
        g_displayLink = [[BEiOSDisplayLink alloc] init];
    }
    return 0;
}

extern "C" BE_API void be_apple_detach_view(void) {
    if (g_displayLink) {
        [g_displayLink invalidate];
#if !__has_feature(objc_arc)
        [g_displayLink release];
#endif
        g_displayLink = nil;
    }
    g_state.window.notifySurfaceDestroyed();
    g_state.platformView = nullptr;
}

#else /* macOS */

@interface BEmacOSDisplayLink : NSObject
@property (nonatomic, strong) NSTimer* timer;
@property (nonatomic, assign) CFTimeInterval lastTimestamp;
@end

@implementation BEmacOSDisplayLink
- (instancetype)init {
    self = [super init];
    if (self) {
        _lastTimestamp = CACurrentMediaTime();
        NSTimer* t = [NSTimer timerWithTimeInterval:(1.0 / 60.0)
                                             target:self
                                           selector:@selector(onTick:)
                                           userInfo:nil
                                            repeats:YES];
        [[NSRunLoop mainRunLoop] addTimer:t forMode:NSRunLoopCommonModes];
        _timer = t;
    }
    return self;
}
/* NOTE: be_engine_step issues GL commands. This callback fires on the main run
 * loop, which does NOT guarantee a current GL/GLES context.
 *   - macOS: prefer to drive rendering from NSOpenGLView's drawRect, OR call
 *            [ctx makeCurrentContext] inside onTick before be_engine_step.
 * If you use the built-in NSTimer, YOU MUST ensure context-current before
 * be_engine_step runs. */
- (void)onTick:(NSTimer*)timer {
    (void)timer;
    CFTimeInterval now = CACurrentMediaTime();
    float dt = static_cast<float>(now - self.lastTimestamp);
    self.lastTimestamp = now;
    if (dt > 0.1f) dt = 0.1f;
    be_engine_step(dt);
}
- (void)invalidate {
    [self.timer invalidate];
    self.timer = nil;
}
@end

static BEmacOSDisplayLink* g_displayLink = nil;

extern "C" BE_API int be_apple_attach_view(void* platformView) {
    if (!platformView) return 1;
    NSView* view = (NSView*)platformView;
    g_state.platformView = platformView;

    /* view.bounds is in POINTS, but the GL framebuffer and the viewport we
     * hand to Renderer::setViewport must be in BACKING PIXELS. On Retina Macs
     * the backing scale factor is 2x; using points would leave the viewport
     * covering only the bottom-left quarter of the framebuffer. Multiply by
     * the backing scale. */
    const NSRect bounds = view.bounds;
    const CGFloat scale = view.window
        ? view.window.backingScaleFactor
        : 1.0;
    be_apple_resize(static_cast<int>(bounds.size.width  * scale),
                    static_cast<int>(bounds.size.height * scale));

    g_state.window.notifySurfaceCreated();
    if (!g_displayLink) {
        g_displayLink = [[BEmacOSDisplayLink alloc] init];
    }
    return 0;
}

extern "C" BE_API void be_apple_detach_view(void) {
    if (g_displayLink) {
        [g_displayLink invalidate];
#if !__has_feature(objc_arc)
        [g_displayLink release];
#endif
        g_displayLink = nil;
    }
    g_state.window.notifySurfaceDestroyed();
    g_state.platformView = nullptr;
}

#endif /* TARGET_OS_IPHONE */
