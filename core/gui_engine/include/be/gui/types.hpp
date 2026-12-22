#ifndef BE_GUI_TYPES_HPP
#define BE_GUI_TYPES_HPP

/* ============================================================================
 * Basicengine - GUI: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * All UI code depends on this header and be/math/types.hpp.
 *
 * Coordinate convention
 * ---------------------
 * UI coordinates are in *logical pixels* (post-DPI, i.e. the resolution of
 * the framebuffer). Layout code applies a DPI scale factor when converting
 * from logical units to device pixels. The default DPI scale is 1.0.
 *
 * Rect is half-open: contains() returns true for [x, x+w) x [y, y+h).
 * ========================================================================== */

#include "be/math/types.hpp"
#include "platform/export.h"

#include <cstdint>

namespace be {
namespace gui {

using math::Vec2;
using math::Vec4;

// ============================================================================
// Rect
// ============================================================================
struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    Rect() = default;
    Rect(float x_, float y_, float w_, float h_)
        : x(x_), y(y_), w(w_), h(h_) {}
    Rect(const Vec2& pos, const Vec2& size)
        : x(pos.x), y(pos.y), w(size.x), h(size.y) {}

    float left()   const { return x; }
    float right()  const { return x + w; }
    float top()    const { return y; }
    float bottom() const { return y + h; }
    float centerX() const { return x + w * 0.5f; }
    float centerY() const { return y + h * 0.5f; }

    Vec2 pos()  const { return { x, y }; }
    Vec2 size() const { return { w, h }; }

    bool empty() const { return w <= 0.0f || h <= 0.0f; }

    bool contains(const Vec2& p) const {
        return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h;
    }

    bool overlaps(const Rect& o) const {
        return x < o.x + o.w && x + w > o.x
            && y < o.y + o.h && y + h > o.y;
    }

    Rect inset(float l, float t, float r, float b) const {
        return { x + l, y + t, w - l - r, h - t - b };
    }

    Rect intersect(const Rect& o) const {
        const float nx = (x > o.x) ? x : o.x;
        const float ny = (y > o.y) ? y : o.y;
        const float nr = (x + w < o.x + o.w) ? (x + w) : (o.x + o.w);
        const float nb = (y + h < o.y + o.h) ? (y + h) : (o.y + o.h);
        return { nx, ny, (nr - nx > 0.0f ? nr - nx : 0.0f),
                        (nb - ny > 0.0f ? nb - ny : 0.0f) };
    }

    bool operator==(const Rect& o) const {
        return x == o.x && y == o.y && w == o.w && h == o.h;
    }
    bool operator!=(const Rect& o) const { return !(*this == o); }
};

// ============================================================================
// Color — premultiplied alpha is NOT assumed; straight RGBA in [0..1]
// ============================================================================
struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    Color() = default;
    Color(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    static Color white()  { return { 1.0f, 1.0f, 1.0f, 1.0f }; }
    static Color black()  { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
    static Color clear()  { return { 0.0f, 0.0f, 0.0f, 0.0f }; }

    Color withAlpha(float a_) const { return { r, g, b, a_ }; }
    Vec4  toVec4() const { return { r, g, b, a }; }
};

// ============================================================================
// Anchors — normalized [0..1] within the parent rect
// ----------------------------------------------------------------------------
// If min != max along an axis, the box STRETCHES along that axis
// (the `size` field is ignored for stretched axes).
// If min == max, the box keeps the `size` field value.
// ============================================================================
struct Anchors {
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;

    static Anchors topLeft()      { return { 0.0f, 0.0f, 0.0f, 0.0f }; }
    static Anchors top()          { return { 0.5f, 0.0f, 0.5f, 0.0f }; }
    static Anchors topRight()     { return { 1.0f, 0.0f, 1.0f, 0.0f }; }
    static Anchors centerLeft()   { return { 0.0f, 0.5f, 0.0f, 0.5f }; }
    static Anchors center()       { return { 0.5f, 0.5f, 0.5f, 0.5f }; }
    static Anchors centerRight()  { return { 1.0f, 0.5f, 1.0f, 0.5f }; }
    static Anchors bottomLeft()   { return { 0.0f, 1.0f, 0.0f, 1.0f }; }
    static Anchors bottom()       { return { 0.5f, 1.0f, 0.5f, 1.0f }; }
    static Anchors bottomRight()  { return { 1.0f, 1.0f, 1.0f, 1.0f }; }

    static Anchors stretch()       { return { 0.0f, 0.0f, 1.0f, 1.0f }; }
    static Anchors topStretch()    { return { 0.0f, 0.0f, 1.0f, 0.0f }; }
    static Anchors bottomStretch() { return { 0.0f, 1.0f, 1.0f, 1.0f }; }
    static Anchors leftStretch()   { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
    static Anchors rightStretch()  { return { 1.0f, 0.0f, 1.0f, 1.0f }; }

    bool isStretchedX() const { return minX != maxX; }
    bool isStretchedY() const { return minY != maxY; }
};

// ============================================================================
// EdgeInsets — used both for margin (outer) and padding (inner)
// ============================================================================
struct EdgeInsets {
    float left   = 0.0f;
    float top    = 0.0f;
    float right  = 0.0f;
    float bottom = 0.0f;

    EdgeInsets() = default;
    EdgeInsets(float l, float t, float r, float b)
        : left(l), top(t), right(r), bottom(b) {}
    explicit EdgeInsets(float all)
        : left(all), top(all), right(all), bottom(all) {}

    float horizontal() const { return left + right; }
    float vertical()   const { return top + bottom; }
};

// ============================================================================
// UIInput — one frame's worth of input
// ----------------------------------------------------------------------------
// Callers fill this each frame from their platform layer (which lives outside
// core/, e.g. platform/main_desktop.cpp), then pass it to UIContext::beginFrame.
//
// "Pressed" means edge-triggered (was up last frame, down this frame).
// "Released" means edge-triggered (was down last frame, up this frame).
// "Down" means current state.
// ============================================================================
struct UIInput {
    Vec2  mousePos{ 0.0f, 0.0f };
    bool  mouseDown[3]      = { false, false, false };
    bool  mousePressed[3]   = { false, false, false };   // just pressed
    bool  mouseReleased[3]  = { false, false, false };   // just released

    float wheelDelta = 0.0f;

    // Keys indexed by platform keycode (0..255). Platform layer maps keys.
    bool  keyDown[256]      = { false };
    bool  keyPressed[256]   = { false };    // just pressed

    // Convenience queries
    bool mouseIsDown(int b)      const { return b >= 0 && b < 3 && mouseDown[b]; }
    bool mouseJustPressed(int b) const { return b >= 0 && b < 3 && mousePressed[b]; }
    bool mouseJustReleased(int b)const { return b >= 0 && b < 3 && mouseReleased[b]; }
};

} // namespace gui
} // namespace be

#endif // BE_GUI_TYPES_HPP
