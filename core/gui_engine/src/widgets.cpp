/* ============================================================================
 * Basicengine - GUI: widget state machines + hit testing
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS headers (Rule 1).
 *
 * Per-frame contract
 * ------------------
 *   ctx.beginFrame(input, dpi);
 *   ... widget calls (button/slider/label/panel/menu) ...
 *   ctx.endFrame();
 *
 * Any widget not called in a frame keeps its stored state but is excluded
 * from hitTest() and drawList() until it is called again.
 *
 * Keycode convention
 * ------------------
 * UIInput::keyDown / keyPressed are indexed 0..255 by a platform keycode
 * (per widgets.hpp). The named constants below (K_TAB, K_SPACE, ...) match
 * the VK-compatible numeric convention used by platforms that map to
 * be::input::Key, whose enum ordering is laid out to align with these
 * values (Tab=9, Enter=13, Shift=16, Escape=27, Space=32, Left=37,
 * Right=39). If a platform backend ever chooses a different numeric
 * mapping it must keep this ordering for keyboard nav to keep working.
 * ========================================================================== */

#include "be/gui/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace be {
namespace gui {

namespace {

// Keycode conventions understood by UIInput (matches the be::input::Key
// numeric ordering used by platform backends that map to be::input::Key).
constexpr int K_TAB   = 9;   // be::input::Key::Tab
constexpr int K_ENTER = 13;  // be::input::Key::Enter
constexpr int K_SHIFT = 16;  // (be::input::Key has LeftShift/RightShift;
                             //  keeping 16 as a generic Shift convention)
constexpr int K_ESC   = 27;  // be::input::Key::Escape
constexpr int K_SPACE = 32;  // be::input::Key::Space
constexpr int K_LEFT  = 37;  // be::input::Key::Left
constexpr int K_RIGHT = 39;  // be::input::Key::Right

} // namespace

// ============================================================================
// FNV-1a 32-bit hash for makeId()
// ============================================================================
WidgetId UIContext::makeId(const char* name) {
    uint32_t h = 2166136261u;
    if (name) {
        for (const char* p = name; *p; ++p) {
            h ^= static_cast<uint8_t>(*p);
            h *= 16777619u;
        }
    }
    return h;
}

// ============================================================================
// Construction
// ============================================================================
UIContext::UIContext() = default;
UIContext::~UIContext() = default;

// ============================================================================
// Frame lifecycle
// ============================================================================
void UIContext::beginFrame(const UIInput& input, float dpiScale) {
    m_input   = input;
    m_dpiScale = (dpiScale > 0.0f) ? dpiScale : 1.0f;

    m_frameId++;
    m_zCounter = 0;
    m_drawList.clear();
    m_focusOrder.clear();
    m_clipStack.clear();

    // Default clip: a very large rect (effectively unclipped)
    m_clipStack.push_back(Rect{ -1.0e7f, -1.0e7f, 2.0e7f, 2.0e7f });
}

void UIContext::endFrame() {
    // Resolve keyboard navigation (Tab / Escape / arrow keys / Space).
    if (autoFocusNav) {
        resolveFocusNav();
    }

    // Drop mouse capture if the button was released anywhere
    if (m_active != BE_INVALID_WIDGET_ID &&
        !m_input.mouseIsDown(0)) {
        m_active = BE_INVALID_WIDGET_ID;
    }

    // Any widget that was focused but is no longer touched/enabled loses focus
    if (m_focused != BE_INVALID_WIDGET_ID) {
        auto it = m_widgets.find(m_focused);
        if (it == m_widgets.end() ||
            it->second.frameId != m_frameId ||
            !it->second.enabled) {
            m_focused = BE_INVALID_WIDGET_ID;
        }
    }
}

// ============================================================================
// Clip stack
// ============================================================================
void UIContext::pushClip(const Rect& clip) {
    if (m_clipStack.empty()) {
        m_clipStack.push_back(clip);
    } else {
        m_clipStack.push_back(m_clipStack.back().intersect(clip));
    }
}

void UIContext::popClip() {
    if (m_clipStack.size() > 1) {
        m_clipStack.pop_back();
    }
}

Rect UIContext::currentClip() const {
    if (m_clipStack.empty()) {
        return Rect{ -1.0e7f, -1.0e7f, 2.0e7f, 2.0e7f };
    }
    return m_clipStack.back();
}

// ============================================================================
// ID allocation
// ============================================================================
WidgetId UIContext::allocId() {
    return m_nextId++;
}

// ============================================================================
// Internal: get or create widget
// ============================================================================
Widget& UIContext::ensureWidget(WidgetId id, WidgetType type) {
    auto it = m_widgets.find(id);
    if (it == m_widgets.end()) {
        Widget w;
        w.id   = id;
        w.type = type;
        auto ins = m_widgets.emplace(id, std::move(w));
        it = ins.first;
    } else {
        it->second.type = type;
    }
    return it->second;
}

void UIContext::pushDrawList(Widget& w) {
    w.frameId = m_frameId;
    w.zOrder  = m_zCounter++;
    w.clip    = currentClip();
    m_drawList.push_back(&w);

    if (w.enabled &&
        (w.type == WidgetType::Button || w.type == WidgetType::Slider)) {
        m_focusOrder.push_back(w.id);
    }
}

// ============================================================================
// Widget: button
// ----------------------------------------------------------------------------
 * Full state machine documented in widgets.hpp.
 * Also supports keyboard activation when focused:
 *   Space / Enter (K_SPACE / K_ENTER) trigger click.
 * ==========================================================================
 */
Widget& UIContext::button(WidgetId id, const Rect& rect,
                          const std::string& label) {
    Widget& w = ensureWidget(id, WidgetType::Button);
    w.rect  = rect;
    w.label = label;
    w.clicked = false;

    // Update draw list + clip BEFORE input processing so focus nav sees this.
    pushDrawList(w);

    const bool hovered =
        w.enabled && rect.contains(m_input.mousePos);

    if (!w.enabled) {
        w.state   = WidgetState::Disabled;
        w.pressed = false;
    } else if (m_active == id) {
        // Mouse is captured by this button
        if (m_input.mouseIsDown(0)) {
            w.state   = WidgetState::Pressed;
            w.pressed = true;
        } else {
            // Released: emit click if pointer is over the button
            w.pressed = false;
            if (hovered) {
                w.clicked = true;
            }
            w.state = hovered ? WidgetState::Hovered : WidgetState::Normal;
            m_active = BE_INVALID_WIDGET_ID;
        }
    } else {
        if (hovered) {
            if (m_input.mouseJustPressed(0)) {
                // Capture the mouse; the press will complete on release.
                m_active  = id;
                w.state   = WidgetState::Pressed;
                w.pressed = true;
            } else {
                w.state = WidgetState::Hovered;
            }
        } else {
            w.state = WidgetState::Normal;
        }
    }

    // Clicking a button also grabs focus (unless disabled).
    if (w.enabled && w.clicked) {
        setFocus(id);
    }

    w.hasFocus = (m_focused == id);

    // Keyboard activation (Space / Enter) when focused
    if (w.enabled && w.hasFocus && !w.clicked) {
        if (m_input.keyPressed[K_SPACE] || m_input.keyPressed[K_ENTER]) {
            w.clicked = true;
        }
    }

    return w;
}

// ============================================================================
// Widget: slider
// ============================================================================
Widget& UIContext::slider(WidgetId id, const Rect& rect,
                          float value, float minValue, float maxValue) {
    Widget& w = ensureWidget(id, WidgetType::Slider);
    w.rect = rect;

    // If the user (or external code) changed the bounds, respect them.
    if (minValue != w.minValue || maxValue != w.maxValue) {
        w.minValue = minValue;
        w.maxValue = maxValue;
        w.value    = math::clampf(w.value, minValue, maxValue);
    }

    // Only seed from caller-provided `value` when we're not actively dragging.
    // While dragging, the widget owns `value` (we do NOT overwrite it with the
    // caller's value until the drag ends).
    const bool wasDragging = w.dragging;
    if (!wasDragging) {
        w.value = math::clampf(value, minValue, maxValue);
    }

    pushDrawList(w);

    const bool hovered =
        w.enabled && rect.contains(m_input.mousePos);

    // Track spans rect minus knob radius on each side
    const float knobR   = static_cast<float>(w.knobSize) * 0.5f;
    const float trackX  = rect.x + knobR;
    const float trackW  = std::max(1.0f, rect.w - knobR * 2.0f);

    auto applyMouseToValue = [&]() {
        const float t = math::clampf(
            (m_input.mousePos.x - trackX) / trackW, 0.0f, 1.0f);
        w.value = math::lerpf(w.minValue, w.maxValue, t);
    };

    if (!w.enabled) {
        w.state    = WidgetState::Disabled;
        w.dragging = false;
    } else if (m_active == id) {
        if (m_input.mouseIsDown(0)) {
            w.state    = WidgetState::Pressed;
            w.dragging = true;
            applyMouseToValue();
        } else {
            w.state    = hovered ? WidgetState::Hovered : WidgetState::Normal;
            w.dragging = false;
            m_active = BE_INVALID_WIDGET_ID;
        }
    } else {
        if (hovered) {
            if (m_input.mouseJustPressed(0)) {
                m_active   = id;
                w.state    = WidgetState::Pressed;
                w.dragging = true;
                applyMouseToValue();
            } else {
                w.state = WidgetState::Hovered;
                w.dragging = false;   // hovering does not mean dragging
            }
        } else {
            w.state = WidgetState::Normal;
            w.dragging = false;       // not hovered -> not dragging
        }
    }

    // Focus: clicking a slider captures focus (unless disabled)
    if (w.enabled && m_active == id) {
        setFocus(id);
    }
    w.hasFocus = (m_focused == id);

    // Keyboard nudging when focused (arrow keys)
    if (w.enabled && w.hasFocus) {
        const float step = (w.maxValue - w.minValue) * 0.01f;
        if (m_input.keyPressed[K_LEFT]) {
            w.value = math::clampf(w.value - step, w.minValue, w.maxValue);
        }
        if (m_input.keyPressed[K_RIGHT]) {
            w.value = math::clampf(w.value + step, w.minValue, w.maxValue);
        }
    }

    return w;
}

// ============================================================================
// Widget: label
// ============================================================================
Widget& UIContext::label(WidgetId id, const Rect& rect,
                         const std::string& text) {
    Widget& w = ensureWidget(id, WidgetType::Label);
    w.rect  = rect;
    w.label = text;
    w.state = WidgetState::Normal;
    w.clicked = false;
    w.pressed = false;
    pushDrawList(w);
    w.hasFocus = false;
    return w;
}

// ============================================================================
// Widget: panel
// ============================================================================
Widget& UIContext::panel(WidgetId id, const Rect& rect) {
    Widget& w = ensureWidget(id, WidgetType::Panel);
    w.rect  = rect;
    w.state = WidgetState::Normal;
    w.clicked = false;
    w.pressed = false;
    pushDrawList(w);
    return w;
}

// ============================================================================
// Widget: menu
// ============================================================================
Widget& UIContext::menu(WidgetId id, const Rect& rect) {
    Widget& w = ensureWidget(id, WidgetType::Menu);
    w.rect  = rect;
    w.state = WidgetState::Normal;
    pushDrawList(w);

    // Track hovered item index by y position (items stacked vertically with
    // height = rect.h / itemCount is not known to us; we track only whether
    // the pointer is inside the menu. Callers can use the menu as a styled
    // panel and lay buttons out inside it.)
    w.hoveredItem = rect.contains(m_input.mousePos) ? 0 : -1;
    return w;
}

// ============================================================================
// Focus
// ============================================================================
void UIContext::setFocus(WidgetId id) {
    if (id == BE_INVALID_WIDGET_ID || id == m_focused) return;
    auto it = m_widgets.find(id);
    if (it == m_widgets.end() || !it->second.enabled) return;

    if (m_focused != BE_INVALID_WIDGET_ID) {
        auto prev = m_widgets.find(m_focused);
        if (prev != m_widgets.end()) prev->second.hasFocus = false;
    }
    m_focused = id;
    it->second.hasFocus = true;
}

void UIContext::clearFocus() {
    if (m_focused != BE_INVALID_WIDGET_ID) {
        auto prev = m_widgets.find(m_focused);
        if (prev != m_widgets.end()) prev->second.hasFocus = false;
        m_focused = BE_INVALID_WIDGET_ID;
    }
}

// ============================================================================
// Focus navigation (Tab / Escape)
// ============================================================================
void UIContext::resolveFocusNav() {
    // Escape clears focus
    if (m_input.keyPressed[K_ESC]) {
        clearFocus();
    }

    // Tab cycles focus through focusable widgets touched this frame.
    // Tab = K_TAB; Shift (K_SHIFT held) reverses direction.
    const bool tabPressed = m_input.keyPressed[K_TAB];
    if (!tabPressed) return;
    if (m_focusOrder.empty()) return;

    const bool reverse = m_input.keyDown[K_SHIFT];

    // Find current focus position
    int curIdx = -1;
    for (size_t i = 0; i < m_focusOrder.size(); ++i) {
        if (m_focusOrder[i] == m_focused) { curIdx = static_cast<int>(i); break; }
    }

    int nextIdx;
    if (curIdx < 0) {
        nextIdx = reverse ? static_cast<int>(m_focusOrder.size()) - 1 : 0;
    } else {
        nextIdx = reverse ? curIdx - 1 : curIdx + 1;
        if (nextIdx < 0) nextIdx = static_cast<int>(m_focusOrder.size()) - 1;
        if (nextIdx >= static_cast<int>(m_focusOrder.size())) nextIdx = 0;
    }

    setFocus(m_focusOrder[static_cast<size_t>(nextIdx)]);
}

// ============================================================================
// Hit testing
// ============================================================================
WidgetId UIContext::hitTest(const Vec2& point) const {
    WidgetId result = BE_INVALID_WIDGET_ID;
    int bestZ = -1;
    for (const Widget* w : m_drawList) {
        if (!w || !w->visible || !w->enabled) continue;
        if (w->type == WidgetType::Label || w->type == WidgetType::Panel
            || w->type == WidgetType::Menu) {
            // Non-interactive (menu is a styled panel; per-item hits not modeled)
            continue;
        }
        if (!w->rect.contains(point)) continue;
        if (w->zOrder > bestZ) {
            bestZ  = w->zOrder;
            result = w->id;
        }
    }
    return result;
}

// ============================================================================
// Widget access
// ============================================================================
Widget* UIContext::find(WidgetId id) {
    auto it = m_widgets.find(id);
    return (it == m_widgets.end()) ? nullptr : &it->second;
}

const Widget* UIContext::find(WidgetId id) const {
    auto it = m_widgets.find(id);
    return (it == m_widgets.end()) ? nullptr : &it->second;
}

} // namespace gui
} // namespace be
