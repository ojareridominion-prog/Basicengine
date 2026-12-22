#ifndef BE_GUI_WIDGETS_HPP
#define BE_GUI_WIDGETS_HPP

/* ============================================================================
 * Basicengine - GUI: widgets and UI context
 * ----------------------------------------------------------------------------
 * A lightweight retained-style context with immediate-mode ergonomics:
 *
 *   - Callers call `button(id, rect, label)` / `slider(...)` / etc. each frame.
 *   - The context keeps per-ID state (hover, pressed, dragging, focused).
 *   - Widgets not touched this frame are excluded from hit-testing and drawing.
 *
 * State machine (buttons)
 * -----------------------
 *   Normal --(mouse enters)--> Hovered
 *   Hovered --(mouse pressed)--> Pressed  [captures mouse]
 *   Pressed --(mouse released inside)--> Hovered + emits clicked
 *   Pressed --(mouse released outside)--> Normal
 *   Hovered --(mouse leaves)--> Normal
 *   Disabled: no transitions
 *
 * Sliders are similar; while active they continuously map mouse x to value.
 *
 * Focus
 * -----
 *   - Clicking a focusable widget (button, slider) grants it focus.
 *   - Tab cycles focus through all enabled focusable widgets in draw order.
 *   - Escape clears focus.
 *   - Keyboard nav (arrow keys on slider, Space/Enter on button) works when
 *     a widget has focus (autoNav must be enabled, see UIContext::autoNav).
 *
 * Clipping
 * --------
 *   - Callers can call `pushClip(rect)` / `popClip()` around widget calls.
 *   - Each widget captures the current clip rect at creation. The renderer
 *     uses it to clip drawing.
 * ========================================================================== */

#include "be/gui/types.hpp"
#include "be/gui/layout.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace be {
namespace gui {

using WidgetId = uint32_t;
constexpr WidgetId BE_INVALID_WIDGET_ID = 0xFFFFFFFFu;

// ============================================================================
// Widget type / state enums
// ============================================================================
enum class WidgetType : uint32_t {
    None = 0,
    Button,
    Slider,
    Label,
    Panel,
    Menu
};

enum class WidgetState : uint32_t {
    Normal = 0,
    Hovered,
    Pressed,      // mouse held down on widget / being dragged
    Disabled,
    Focused       // (informational; see hasFocus flag for actual focus)
};

// ============================================================================
// Widget — one struct carries fields for all types
// ----------------------------------------------------------------------------
 * Only the fields relevant to `type` are meaningful. Unused fields hold
 * safe defaults. This keeps iteration and hit-testing simple (one map,
 * one loop) at the cost of a slightly larger struct.
 * ==========================================================================
 */
struct Widget {
    // --- Common fields -----------------------------------------------------
    WidgetId    id      = BE_INVALID_WIDGET_ID;
    WidgetType  type    = WidgetType::None;
    WidgetState state   = WidgetState::Normal;

    bool visible  = true;
    bool enabled  = true;
    bool hasFocus = false;

    Rect rect;          // pixel-space rect (post-layout)
    Rect clip;          // pixel-space clip rect (inherited from pushClip)

    int  zOrder  = 0;   // higher = drawn later = on top
    uint32_t frameId = 0;   // last frame this widget was touched

    // --- Button fields -----------------------------------------------------
    std::string label;
    bool clicked = false;   // true for ONE frame when a click completes
    bool pressed = false;   // mouse currently held down on this button
    bool toggled = false;   // for toggle-style buttons

    Color normalColor   { 0.30f, 0.30f, 0.30f, 1.0f };
    Color hoverColor    { 0.40f, 0.40f, 0.40f, 1.0f };
    Color pressedColor  { 0.20f, 0.20f, 0.20f, 1.0f };
    Color disabledColor { 0.15f, 0.15f, 0.15f, 1.0f };
    Color textColor     { 1.00f, 1.00f, 1.00f, 1.0f };

    // --- Slider fields -----------------------------------------------------
    float value     = 0.0f;
    float minValue  = 0.0f;
    float maxValue  = 1.0f;
    bool  dragging  = false;
    int   trackThickness = 6;
    int   knobSize       = 16;
    Color trackColor     { 0.20f, 0.20f, 0.20f, 1.0f };
    Color fillColor      { 0.30f, 0.60f, 0.90f, 1.0f };
    Color knobColor      { 0.90f, 0.90f, 0.90f, 1.0f };

    // --- Label fields ------------------------------------------------------
    float fontSize = 14.0f;

    // --- Panel fields ------------------------------------------------------
    Color backgroundColor { 0.15f, 0.15f, 0.15f, 0.90f };
    Color borderColor     { 0.30f, 0.30f, 0.30f, 1.00f };
    float borderWidth     = 1.0f;
    float cornerRadius    = 0.0f;

    // --- Menu fields -------------------------------------------------------
    bool  open = false;
    int   hoveredItem = -1;   // index of hovered menu item, -1 for none
};

// ============================================================================
// UIContext — per-frame widget state and hit testing
// ============================================================================
class BE_API UIContext {
public:
    UIContext();
    ~UIContext();

    // ---- Frame lifecycle --------------------------------------------------

    /* Begin a new frame. `input` is copied; `dpiScale` is applied by layout
     * callers (the widget rects passed to button()/slider()/etc. are already
     * in pixel space). */
    void beginFrame(const UIInput& input, float dpiScale = 1.0f);

    /* End the frame: resolves focus, clears per-frame flags, updates the
     * active-hover cache, and resets zOrder counters for the next frame. */
    void endFrame();

    // ---- Widget calls (immediate-mode style) ------------------------------

    /* Button. `rect` is the pixel-space rect already computed by layout.
     * Sets `clicked = true` for one frame when a click completes. */
    Widget& button(WidgetId id, const Rect& rect, const std::string& label);

    /* Slider. The value field will be written back if the user drags. */
    Widget& slider(WidgetId id, const Rect& rect, float value,
                   float minValue, float maxValue);

    /* Label (non-interactive). */
    Widget& label(WidgetId id, const Rect& rect, const std::string& text);

    /* Panel (container background). Callers draw children on top. */
    Widget& panel(WidgetId id, const Rect& rect);

    /* Menu (like a panel + optional item-highlight tracking). */
    Widget& menu(WidgetId id, const Rect& rect);

    // ---- Clipping ---------------------------------------------------------

    /* Push a clip rect; subsequent widgets capture it. Clip stack is cleared
     * at beginFrame(). The default clip is the full viewport. */
    void pushClip(const Rect& clip);
    void popClip();
    Rect currentClip() const;

    // ---- Focus ------------------------------------------------------------

    void     setFocus(WidgetId id);
    void     clearFocus();
    WidgetId focused() const { return m_focused; }
    bool     hasFocus() const { return m_focused != BE_INVALID_WIDGET_ID; }

    // ---- Hit testing ------------------------------------------------------

    /* Return the topmost widget under `point` that was touched this frame,
     * is visible and enabled, and whose rect contains the point. Returns
     * BE_INVALID_WIDGET_ID if none. */
    WidgetId hitTest(const Vec2& point) const;

    // ---- State access -----------------------------------------------------

    const UIInput& input() const { return m_input; }
    float          dpiScale() const { return m_dpiScale; }

    /* Widgets touched this frame, in draw order (back-to-front). Useful for
     * rendering: iterate and emit primitives. */
    const std::vector<Widget*>& drawList() const { return m_drawList; }

    /* Look up a widget by ID (or nullptr). */
    Widget* find(WidgetId id);
    const Widget* find(WidgetId id) const;

    /* Allocate a new unique ID. Convenience for callers that don't have
     * persistent IDs. */
    WidgetId allocId();

    /* Compute a stable ID from a string (FNV-1a 32-bit). Collisions are
     * possible but rare in practice; use explicit IDs for critical widgets. */
    static WidgetId makeId(const char* name);

    // ---- Toggles ----------------------------------------------------------

    /* When true (default), Tab cycles focus, Escape clears it, arrow keys
     * move slider values, Space/Enter trigger focused buttons. */
    bool autoFocusNav = true;

private:
    Widget& ensureWidget(WidgetId id, WidgetType type);
    void    pushDrawList(Widget& w);
    void    resolveFocusNav();

    std::unordered_map<WidgetId, Widget> m_widgets;
    std::vector<Widget*>                 m_drawList;   // touch order, this frame
    std::vector<Rect>                    m_clipStack;

    UIInput   m_input;
    float     m_dpiScale   = 1.0f;
    uint32_t  m_frameId    = 0;

    WidgetId  m_focused = BE_INVALID_WIDGET_ID;
    WidgetId  m_active  = BE_INVALID_WIDGET_ID;   // mouse captured by this widget
    WidgetId  m_hovered = BE_INVALID_WIDGET_ID;   // last frame's hovered widget

    int       m_zCounter = 0;
    WidgetId  m_nextId   = 1;

    // Reusable temp for Tab order (built during frame, used in resolveFocusNav)
    std::vector<WidgetId> m_focusOrder;
};

} // namespace gui
} // namespace be

#endif // BE_GUI_WIDGETS_HPP
