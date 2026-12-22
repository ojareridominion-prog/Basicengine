/* ============================================================================
 * Basicengine - input: action bindings implementation
 * ----------------------------------------------------------------------------
 * Pure C++17, no OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * ========================================================================== */

#include "be/input/action_map.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace be {
namespace input {

namespace {

// Very negative sentinel so "lastPressAge" behaves as "infinity" until a
// real press happens. Chosen to be finite to avoid NaN in arithmetic.
constexpr float kNeverPressedTime = -1.0e9f;

inline bool hasBeenPressed(float lastPressTime) {
    return lastPressTime > kNeverPressedTime * 0.5f;
}

} // namespace

ActionMap::ActionMap() = default;

// ----------------------------------------------------------------------------
// Binding management
// ----------------------------------------------------------------------------
void ActionMap::bindKey(const std::string& action, Key key) {
    ActionBinding b;
    b.type = BindingType::Key;
    b.key  = key;
    m_actions[action].bindings.push_back(b);
}

void ActionMap::bindMouse(const std::string& action, MouseButton btn) {
    ActionBinding b;
    b.type  = BindingType::MouseButton;
    b.mouse = btn;
    m_actions[action].bindings.push_back(b);
}

void ActionMap::bindGamepadButton(const std::string& action,
                                  GamepadButton btn, int gamepadIndex) {
    ActionBinding b;
    b.type         = BindingType::GamepadButton;
    b.button       = btn;
    b.gamepadIndex = gamepadIndex;
    m_actions[action].bindings.push_back(b);
}

void ActionMap::bindGamepadAxis(const std::string& action, GamepadAxis axis,
                                float threshold, int gamepadIndex,
                                float direction) {
    ActionBinding b;
    b.type          = BindingType::GamepadAxis;
    b.axis          = axis;
    b.axisThreshold = threshold;
    b.gamepadIndex  = gamepadIndex;
    b.axisDirection = direction >= 0.0f ? 1.0f : -1.0f;
    m_actions[action].bindings.push_back(b);
}

void ActionMap::bindTouch(const std::string& action, int touchSlot) {
    ActionBinding b;
    b.type      = BindingType::Touch;
    b.touchSlot = touchSlot;
    m_actions[action].bindings.push_back(b);
}

void ActionMap::clearBindings(const std::string& action) {
    auto it = m_actions.find(action);
    if (it != m_actions.end()) {
        it->second.bindings.clear();
    }
}

void ActionMap::clearAll() {
    m_actions.clear();
}

// ----------------------------------------------------------------------------
// Evaluate one binding against current input
// ----------------------------------------------------------------------------
void ActionMap::evalBinding(const ActionBinding& b,
                            const KeyboardMouse& km,
                            const TouchGamepad& tg,
                            bool& outDown,
                            bool& outPressed,
                            bool& outReleased,
                            float& outValue) {
    switch (b.type) {
    case BindingType::Key: {
        outDown     = km.keyDown(b.key);
        outPressed  = km.keyPressed(b.key);
        outReleased = km.keyReleased(b.key);
        outValue    = outDown ? 1.0f : 0.0f;
        break;
    }
    case BindingType::MouseButton: {
        outDown     = km.mouseDown(b.mouse);
        outPressed  = km.mousePressed(b.mouse);
        outReleased = km.mouseReleased(b.mouse);
        outValue    = outDown ? 1.0f : 0.0f;
        break;
    }
    case BindingType::GamepadButton: {
        if (b.gamepadIndex < 0) {
            // "Any connected pad" semantics.
            for (int i = 0; i < BE_MAX_GAMEPADS; ++i) {
                if (!tg.gamepadConnected(i)) continue;
                if (tg.gamepadButtonDown(i, b.button)) {
                    outDown  = true;
                    outValue = 1.0f;
                }
                if (tg.gamepadButtonPressed(i, b.button))  outPressed  = true;
                if (tg.gamepadButtonReleased(i, b.button)) outReleased = true;
            }
        } else if (tg.gamepadConnected(b.gamepadIndex)) {
            outDown     = tg.gamepadButtonDown(b.gamepadIndex, b.button);
            outPressed  = tg.gamepadButtonPressed(b.gamepadIndex, b.button);
            outReleased = tg.gamepadButtonReleased(b.gamepadIndex, b.button);
            outValue    = outDown ? 1.0f : 0.0f;
        }
        break;
    }
    case BindingType::GamepadAxis: {
        // Axis-as-button. Value = scaled magnitude past threshold.
        // Press/release edges are NOT set here; ActionMap::update() derives
        // them from the action's previous "down" state so smooth axis
        // crossings behave as single edges.
        auto evalPad = [&](int pad) {
            if (!tg.gamepadConnected(pad)) return;
            const float raw = tg.gamepadAxis(pad, b.axis) * b.axisDirection;
            if (raw > b.axisThreshold) {
                const float denom  = 1.0f - b.axisThreshold;
                const float scaled = (denom > 1.0e-6f)
                                     ? (raw - b.axisThreshold) / denom
                                     : 1.0f;
                outDown  = true;
                outValue = std::max(outValue, std::min(1.0f, scaled));
            }
        };
        if (b.gamepadIndex < 0) {
            for (int i = 0; i < BE_MAX_GAMEPADS; ++i) evalPad(i);
        } else {
            evalPad(b.gamepadIndex);
        }
        break;
    }
    case BindingType::Touch: {
        const TouchPoint& p = tg.touchPoint(b.touchSlot);
        outDown     = p.active;
        outPressed  = p.pressed;
        outReleased = p.released;
        outValue    = p.active ? 1.0f : 0.0f;
        break;
    }
    }
}

// ----------------------------------------------------------------------------
// Evaluation
// ----------------------------------------------------------------------------
void ActionMap::update(const KeyboardMouse& km, const TouchGamepad& tg, float dt) {
    m_time += (dt > 0.0f ? dt : 0.0f);

    for (auto& entry : m_actions) {
        ActionData& data = entry.second;
        const ActionState prev = data.state;

        bool  anyDown     = false;
        bool  anyPressed  = false;
        bool  anyReleased = false;
        float bestValue   = 0.0f;

        for (const ActionBinding& b : data.bindings) {
            bool  bDown     = false;
            bool  bPressed  = false;
            bool  bReleased = false;
            float bValue    = 0.0f;

            evalBinding(b, km, tg, bDown, bPressed, bReleased, bValue);

            anyDown     = anyDown     || bDown;
            anyPressed  = anyPressed  || bPressed;
            anyReleased = anyReleased || bReleased;
            if (bValue > bestValue) bestValue = bValue;
        }

        // Synthesize edges from down-state transitions. This covers:
        //   - axis-as-button crossings (which don't report edges themselves)
        //   - multiple bindings where one key replaces another mid-press
        if (!prev.down && anyDown) anyPressed  = true;
        if ( prev.down && !anyDown) anyReleased = true;

        ActionState next;
        next.down          = anyDown;
        next.pressed       = anyPressed;
        next.released      = anyReleased;
        next.value         = bestValue;
        next.lastPressTime = anyPressed ? m_time : prev.lastPressTime;

        data.state = next;
    }
}

// ----------------------------------------------------------------------------
// Queries
// ----------------------------------------------------------------------------
bool ActionMap::actionDown(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return false;
    return it->second.state.down;
}

bool ActionMap::actionPressed(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return false;
    return it->second.state.pressed;
}

bool ActionMap::actionReleased(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return false;
    return it->second.state.released;
}

float ActionMap::actionValue(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return 0.0f;
    return it->second.state.value;
}

// ----------------------------------------------------------------------------
// Buffered queries
// ----------------------------------------------------------------------------
bool ActionMap::actionBuffered(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return false;
    const ActionState& s = it->second.state;
    if (!hasBeenPressed(s.lastPressTime)) return false;
    return (m_time - s.lastPressTime) <= m_bufferWindow;
}

bool ActionMap::consumeBuffered(const std::string& action) {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) return false;
    ActionState& s = it->second.state;
    if (!hasBeenPressed(s.lastPressTime)) return false;
    if ((m_time - s.lastPressTime) <= m_bufferWindow) {
        s.lastPressTime = kNeverPressedTime;
        return true;
    }
    return false;
}

float ActionMap::lastPressAge(const std::string& action) const {
    auto it = m_actions.find(action);
    if (it == m_actions.end()) {
        return std::numeric_limits<float>::infinity();
    }
    const ActionState& s = it->second.state;
    if (!hasBeenPressed(s.lastPressTime)) {
        return std::numeric_limits<float>::infinity();
    }
    return m_time - s.lastPressTime;
}

// ----------------------------------------------------------------------------
// Frame / clock
// ----------------------------------------------------------------------------
void ActionMap::beginFrame() {
    // Nothing to do; per-frame edge flags are cleared in endFrame().
}

void ActionMap::endFrame() {
    // Clear edge flags. lastPressTime is preserved so buffered queries keep
    // working across frame boundaries.
    for (auto& entry : m_actions) {
        entry.second.state.pressed  = false;
        entry.second.state.released = false;
    }
}

} // namespace input
} // namespace be
