/* ============================================================================
 * Basicengine - GUI: layout engine implementation
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS headers (Rule 1).
 * ========================================================================== */

#include "be/gui/layout.hpp"

#include <algorithm>

namespace be {
namespace gui {

namespace {

inline float scaleOf(const LayoutProps& p, float dpiScale) {
    return p.dpiScale ? dpiScale : 1.0f;
}

} // namespace

// ----------------------------------------------------------------------------
// anchorRect
// ----------------------------------------------------------------------------
Rect anchorRect(const Rect& parentRect,
                const Anchors& anchors,
                const Vec2& offset,
                const Vec2& size,
                float dpiScale) {
    const float s = dpiScale;

    // Anchor points in the parent rect
    const float ax0 = parentRect.x + parentRect.w * anchors.minX;
    const float ay0 = parentRect.y + parentRect.h * anchors.minY;
    const float ax1 = parentRect.x + parentRect.w * anchors.maxX;
    const float ay1 = parentRect.y + parentRect.h * anchors.maxY;

    // Offset (always applied, shifts the rect)
    const float ox = offset.x * s;
    const float oy = offset.y * s;

    // Size: stretched axes use anchor spread (offset must NOT grow the rect);
    // non-stretched use `size` (logical, scaled by dpiScale).
    const float w = anchors.isStretchedX() ? (ax1 - ax0) : (size.x * s);
    const float h = anchors.isStretchedY() ? (ay1 - ay0) : (size.y * s);

    return { ax0 + ox, ay0 + oy, w, h };
}

// ----------------------------------------------------------------------------
// contentRect
// ----------------------------------------------------------------------------
Rect contentRect(const Rect& rect, const EdgeInsets& padding, float dpiScale) {
    const float l = padding.left   * dpiScale;
    const float t = padding.top    * dpiScale;
    const float r = padding.right  * dpiScale;
    const float b = padding.bottom * dpiScale;
    return rect.inset(l, t, r, b);
}

// ----------------------------------------------------------------------------
// computeRect
// ----------------------------------------------------------------------------
Rect computeRect(const Rect& parentRect,
                 const LayoutProps& props,
                 float dpiScale) {
    const float s = scaleOf(props, dpiScale);

    // 1. Apply margin to parent -> anchor area
    const float ml = props.margin.left   * s;
    const float mt = props.margin.top    * s;
    const float mr = props.margin.right  * s;
    const float mb = props.margin.bottom * s;
    const Rect anchorArea = parentRect.inset(ml, mt, mr, mb);

    // 2. Clamp preferred size to [minSize, maxSize] (DPI-scaled)
    const float minW = props.minSize.x * s;
    const float minH = props.minSize.y * s;
    const float maxW = props.maxSize.x * s;
    const float maxH = props.maxSize.y * s;

    // Scale size ONCE to pixels here; anchorRect will receive dpiScale=1.0.
    Vec2 size = props.size;
    size.x = (minW > 0.0f) ? std::max(size.x * s, minW) : (size.x * s);
    size.y = (minH > 0.0f) ? std::max(size.y * s, minH) : (size.y * s);
    if (maxW > 0.0f && size.x > maxW) size.x = maxW;
    if (maxH > 0.0f && size.y > maxH) size.y = maxH;

    // 3. Anchor placement (size is already pixel-space; dpiScale=1.0)
    return anchorRect(anchorArea, props.anchors, props.offset, size, 1.0f);
}

// ----------------------------------------------------------------------------
// centerIn
// ----------------------------------------------------------------------------
Rect centerIn(const Rect& parentRect, const Vec2& size, float dpiScale) {
    const float w = size.x * dpiScale;
    const float h = size.y * dpiScale;
    return {
        parentRect.x + (parentRect.w - w) * 0.5f,
        parentRect.y + (parentRect.h - h) * 0.5f,
        w, h
    };
}

} // namespace gui
} // namespace be
