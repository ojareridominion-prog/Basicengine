/* ============================================================================
 * Basicengine - Apple (iOS / macOS) lifecycle glue
 * ----------------------------------------------------------------------------
 * Objective-C++ file. Provides:
 *   - Public C entry points: be_version_string / be_engine_init /
 *     be_engine_step / be_engine_shutdown (Rule 2).
 *   - be_apple_attach_view(void*)  — takes a UIView* (iOS) or NSView* (macOS),
 *                                    reads initial bounds, and installs a
 *                                    display-link (CADisplayLink on iOS,
 *                                    NSTimer on macOS) that drives
 *                                    be_engine_step() each frame.
 *   - be_apple_detach_view()
 *   - be_apple_resize(w, h)        — call from layoutSubviews / setFrameSize.
 *   - be_apple_touch(action, pointerId, x, y)
 *   - be_apple_key(keyCode, down)
 *
 * Rule 1: this is a platform file, so OS / UIKit / AppKit / QuartzCore headers
 * are allowed. No `core/` headers are modified.
 *
 * App integration sketch:
 *   iOS  : create a UIViewController, override touchesBegan/Moved/Ended/Cancelled
 *          to call be_apple_touch(), call be_apple_attach_view(self.view).
 *   macOS: create an NSWindow with a content NSView, override keyDown/keyUp on
 *          that NSView to call be_apple_key(), call be_apple_attach_view(view).
 *
 * The display-link helper is a singleton that lives for the process lifetime.
 * With ARC disabled (default for ObjC++ in this project), ownership is balanced
 * manually in attach/detach.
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
#include "be/rendering/gfx_backend.hpp"
#include "be/input/input_types.hpp"

#include <cstdint>
#include <cstdio>

namespace {

struct AppleEngineState {
    be::rendering::GfxBackend* backend = nullptr;
    bool initialized = false;
    int  width  = 0;
    int  height = 0;
    void* platformView = nullptr;  // UIView* / NSView* (not owned)

    struct TouchSlot {
        bool    active    = false;
        int32_t pointerId = -1;
        float   x = 0.0f;
        float   y = 0.0f;
    };
    TouchSlot touches[be::input::BE_MAX_TOUCH_POINTS];

    bool keys[be::input::BE_MAX_KEYS] = { false };
};

AppleEngineState g_state;

int findOrAllocTouchSlot(int32_t pointerId, int action) {
    for (int i = 0; i < be::input::BE_MAX_TOUCH_POINTS; ++i) {
        if (g_state.touches[i].active &&
            g_state.touches[i].pointerId == pointerId) {
            return i;
        }
    }
    if (action != 0) return -1;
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
        std::fprintf(stderr, "Basicengine: failed to create graphics backend\n");
        return 1;
    }
    g_state.initialized = true;
    std::fprintf(stdout, "Basicengine %s initialized (backend: %s)\n",
                 BE_VERSION_STRING, g_state.backend->name());
    return 0;
}

BE_API void be_engine_step(float dt) {
    if (!g_state.backend) return;

    g_state.backend->clearColor(0.1f, 0.2f, 0.3f, 1.0f);
    be::rendering::ClearFlags flags;
    g_state.backend->clear(flags);
    g_state.backend->present();

    (void)dt;
}

BE_API void be_engine_shutdown(void) {
    if (g_state.backend) {
        delete g_state.backend;
        g_state.backend = nullptr;
    }
    g_state.initialized = false;
    g_state.platformView = nullptr;
    for (auto& t : g_state.touches) {
        t.active    = false;
        t.pointerId = -1;
    }
    for (bool& k : g_state.keys) k = false;
}

/* Touch input. action: 0=DOWN, 1=UP, 2=MOVE, 3=CANCEL.
 * x/y are in the view's logical coordinate space (points). */
BE_API void be_apple_touch(int32_t action, int32_t pointerId,
                           float x, float y) {
    const int slot = findOrAllocTouchSlot(pointerId, action);
    if (slot < 0) return;

    switch (action) {
        case 0: /* DOWN */
            g_state.touches[slot].active = true;
            g_state.touches[slot].x = x;
            g_state.touches[slot].y = y;
            break;
        case 2: /* MOVE */
            g_state.touches[slot].x = x;
            g_state.touches[slot].y = y;
            break;
        case 1: /* UP */
        case 3: /* CANCEL */
            g_state.touches[slot].active    = false;
            g_state.touches[slot].pointerId = -1;
            break;
        default:
            break;
    }
}

/* Key input. keyCode is the platform virtual keycode; the input library
 * maps it to be::input::Key. Ranges above BE_MAX_KEYS are ignored. */
BE_API void be_apple_key(int32_t keyCode, bool down) {
    if (keyCode < 0 || keyCode >= be::input::BE_MAX_KEYS) return;
    g_state.keys[keyCode] = down;
}

BE_API void be_apple_resize(int width, int height) {
    g_state.width  = width;
    g_state.height = height;
    if (g_state.backend) {
        g_state.backend->setViewport(0, 0, width, height);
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
- (void)onTick:(CADisplayLink*)link {
    CFTimeInterval now = link.timestamp;
    float dt = static_cast<float>(now - self.lastTimestamp);
    self.lastTimestamp = now;
    if (dt > 0.1f) dt = 0.1f;  // clamp against stalls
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
    const CGRect bounds = view.bounds;
    be_apple_resize(static_cast<int>(bounds.size.width),
                    static_cast<int>(bounds.size.height));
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
    const NSRect bounds = view.bounds;
    be_apple_resize(static_cast<int>(bounds.size.width),
                    static_cast<int>(bounds.size.height));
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
    g_state.platformView = nullptr;
}

#endif /* TARGET_OS_IPHONE */
