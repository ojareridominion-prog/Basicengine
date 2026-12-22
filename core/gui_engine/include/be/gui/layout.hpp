#ifndef BE_GUI_LAYOUT_HPP
#define BE_GUI_LAYOUT_HPP

/* ============================================================================
 * Basicengine - GUI: layout engine
 * ----------------------------------------------------------------------------
 * Computes UI rectangles from anchor + margin + padding + size props.
 *
 * DPI scaling
 * -----------
 * All numeric fields in LayoutProps (offsets, sizes, min/max, margins,
 * padding) are in *logical* units (device-independent). They are multiplied
 * by `dpiScale` when producing the final pixel-space Rect. The DPI scale is
 * typically the display's backing scale factor (e.g. 2.0 on Retina, 1.5 on
 * Windows 150% scaling, 1.0 on standard displays).
 *
 * Usage
 * -----
 *   LayoutProps p;
 *   p.anchors = Anchors::stretch();
 *   p.margin  = EdgeInsets(8.0f);          // 8 logical px around the box
 *   p.padding = EdgeInsets(4.0f, 2.0f, 4.0f, 2.0f);
 *   p.size    = { 200.0f, 40.0f };         // ignored on stretched axes
 *   Rect r = computeRect(parentRect, p, dpiScale);
 *   Rect inner = contentRect(r, p.padding, dpiScale);
 * ========================================================================== */

#include "be/gui/types.hpp"
#include "platform/export.h"

namespace be {
namespace gui {

// ============================================================================
// LayoutProps — per-box layout description
// ============================================================================
struct LayoutProps {
    Anchors    anchors = Anchors::topLeft();
    EdgeInsets margin;                 // applied OUTSIDE the anchor area
    EdgeInsets padding;                // applied INSIDE the final rect

    Vec2 offset  { 0.0f, 0.0f };       // additional offset from anchor point
    Vec2 size    { 100.0f, 30.0f };    // preferred size (non-stretched axes)
    Vec2 minSize { 0.0f, 0.0f };       // lower bound for preferred size
    Vec2 maxSize { 1.0e6f, 1.0e6f };   // upper bound for preferred size

    bool dpiScale = true;              // if false, dpiScale is treated as 1.0
};

// ============================================================================
// Layout functions
// ============================================================================

/* Compute the pixel-space rect for a UI element inside `parentRect`.
 *
 * Algorithm:
 *   1. Apply `margin` to parentRect -> `anchorArea` (margin is DPI-scaled).
 *   2. Clamp preferred `size` to [minSize, maxSize] (all DPI-scaled).
 *   3. Compute the rect via `anchors` inside `anchorArea`:
 *        - Stretched axes: rect spans anchor min..max (size ignored).
 *        - Non-stretched axes: rect uses `size` at the anchor position.
 *      Add `offset` (DPI-scaled) to the final position.
 *   4. Return the rect (no further clamping).
 *
 * `dpiScale` is ignored when `props.dpiScale == false`. */
BE_API Rect computeRect(const Rect& parentRect,
                        const LayoutProps& props,
                        float dpiScale);

/* Compute the inner content rect by applying `padding` to `rect`. */
BE_API Rect contentRect(const Rect& rect,
                        const EdgeInsets& padding,
                        float dpiScale);

/* Convenience: anchor-based placement without the full LayoutProps. */
BE_API Rect anchorRect(const Rect& parentRect,
                       const Anchors& anchors,
                       const Vec2& offset,
                       const Vec2& size,
                       float dpiScale);

/* Convenience: center a box of `size` inside `parentRect`. */
BE_API Rect centerIn(const Rect& parentRect,
                     const Vec2& size,
                     float dpiScale);

} // namespace gui
} // namespace be

#endif // BE_GUI_LAYOUT_HPP
