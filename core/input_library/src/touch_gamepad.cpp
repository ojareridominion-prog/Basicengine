/* ============================================================================
 * Basicengine - input: touch + gamepad state accumulator implementation
 * ========================================================================== */

#include "be/input/touch_gamepad.hpp"

#include <cmath>
#include <cstring>

namespace be {
namespace input {

namespace {

inline bool validGamepad(int idx) {
    return idx >= 0 && idx < BE_MAX_GAMEPADS;
}

inline float clampUnit(float v) {
    return v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v);
}

} // namespace

TouchGamepad::TouchGamepad() {
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        clearSlot(i);
    }
}

// ----------------------------------------------------------------------------
// Touch slot helpers
// ----------------------------------------------------------------------------
int TouchGamepad::findSlotByTouchId(int pointerId) const {
    if (pointerId < 0) return -1;
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        if (m_points[i].active && m_points[i].id == pointerId) {
            return i;
        }
    }
    return -1;
}

int TouchGamepad::allocSlot() {
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        if (!m_points[i].active) return i;
    }
    return -1;
}

void TouchGamepad::clearSlot(int slot) {
    if (slot < 0 || slot >= BE_MAX_TOUCH_POINTS) return;
    m_points[slot]          = TouchPoint{};
    m_touchStartTime[slot]  = 0.0f;
}

// ----------------------------------------------------------------------------
// Feed: touch
// ----------------------------------------------------------------------------
int TouchGamepad::touchDown(int pointerId, float x, float y) {
    int slot = findSlotByTouchId(pointerId);
    if (slot < 0) slot = allocSlot();
    if (slot < 0) return -1;   // full

    TouchPoint& p = m_points[slot];
    p.id         = pointerId;
    p.active     = true;
    p.x          = x;
    p.y          = y;
    p.dx         = 0.0f;
    p.dy         = 0.0f;
    p.pressure   = 1.0f;
    p.pressed    = true;
    p.released   = false;
    p.wasTap     = false;
    p.isDrag     = false;
    p.startX     = x;
    p.startY     = y;
    m_touchStartTime[slot] = m_elapsed;
    return slot;
}

int TouchGamepad::touchMove(int pointerId, float x, float y) {
    const int slot = findSlotByTouchId(pointerId);
    if (slot < 0) return -1;

    TouchPoint& p = m_points[slot];
    p.dx = x - p.x;
    p.dy = y - p.y;
    p.x  = x;
    p.y  = y;

    const float mx = p.x - p.startX;
    const float my = p.y - p.startY;
    if ((mx * mx + my * my) > (m_dragMoveThreshold * m_dragMoveThreshold)) {
        p.isDrag = true;
    }
    return slot;
}

int TouchGamepad::touchUp(int pointerId) {
    const int slot = findSlotByTouchId(pointerId);
    if (slot < 0) return -1;

    TouchPoint& p = m_points[slot];
    p.dx       = 0.0f;
    p.dy       = 0.0f;
    p.released = true;

    const float mx = p.x - p.startX;
    const float my = p.y - p.startY;
    const float moveSq = mx * mx + my * my;
    const float dur = m_elapsed - m_touchStartTime[slot];

    if (moveSq <= (m_tapMoveThreshold * m_tapMoveThreshold) &&
        dur <= m_tapMaxDuration) {
        p.wasTap = true;
    }
    // Active flag is cleared in endFrame() so queries can still observe
    // the released/wasTap flags during the current frame.
    return slot;
}

void TouchGamepad::touchCancel(int pointerId) {
    const int slot = findSlotByTouchId(pointerId);
    if (slot < 0) return;
    TouchPoint& p = m_points[slot];
    p.dx       = 0.0f;
    p.dy       = 0.0f;
    p.released = true;
    // No tap for cancelled touches.
    p.wasTap   = false;
}

// ----------------------------------------------------------------------------
// Query: touch
// ----------------------------------------------------------------------------
int TouchGamepad::touchCount() const {
    int n = 0;
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        if (m_points[i].active) ++n;
    }
    return n;
}

const TouchPoint& TouchGamepad::touchPoint(int index) const {
    static TouchPoint s_empty{};
    if (index < 0 || index >= BE_MAX_TOUCH_POINTS) return s_empty;
    return m_points[index];
}

const TouchPoint* TouchGamepad::findTouch(int pointerId) const {
    const int slot = findSlotByTouchId(pointerId);
    if (slot < 0) return nullptr;
    return &m_points[slot];
}

bool TouchGamepad::anyTap() const {
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        if (m_points[i].active && m_points[i].wasTap) return true;
    }
    return false;
}

bool TouchGamepad::anyDrag() const {
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        if (m_points[i].active && m_points[i].isDrag) return true;
    }
    return false;
}

// ----------------------------------------------------------------------------
// Feed: gamepad
// ----------------------------------------------------------------------------
void TouchGamepad::setGamepadConnected(int index, bool connected) {
    if (!validGamepad(index)) return;
    GamepadState& g = m_gamepads[index];
    if (g.connected == connected) return;

    if (!connected) {
        // Drop stale input on disconnect.
        std::memset(g.buttons,         0, sizeof(g.buttons));
        std::memset(g.buttonsPressed,  0, sizeof(g.buttonsPressed));
        std::memset(g.buttonsReleased, 0, sizeof(g.buttonsReleased));
        std::memset(g.axes,            0, sizeof(g.axes));
        g.rumbleLow      = 0.0f;
        g.rumbleHigh     = 0.0f;
        g.rumbleDuration = 0.0f;
    }
    g.connected = connected;
}

void TouchGamepad::setGamepadButton(int index, GamepadButton btn, bool down) {
    if (!validGamepad(index)) return;
    const int bi = static_cast<int>(btn);
    if (bi < 0 || bi >= static_cast<int>(GamepadButton::Count)) return;

    GamepadState& g = m_gamepads[index];
    if (!g.connected) return;

    if (down && !g.buttons[bi]) {
        g.buttonsPressed[bi] = true;
    } else if (!down && g.buttons[bi]) {
        g.buttonsReleased[bi] = true;
    }
    g.buttons[bi] = down;
}

void TouchGamepad::setGamepadAxis(int index, GamepadAxis axis, float value) {
    if (!validGamepad(index)) return;
    const int ai = static_cast<int>(axis);
    if (ai < 0 || ai >= static_cast<int>(GamepadAxis::Count)) return;

    GamepadState& g = m_gamepads[index];
    if (!g.connected) return;
    g.axes[ai] = clampUnit(value);
}

// ----------------------------------------------------------------------------
// Query: gamepad
// ----------------------------------------------------------------------------
bool TouchGamepad::gamepadConnected(int index) const {
    if (!validGamepad(index)) return false;
    return m_gamepads[index].connected;
}

const GamepadState& TouchGamepad::gamepad(int index) const {
    static GamepadState s_empty{};
    if (!validGamepad(index)) return s_empty;
    return m_gamepads[index];
}

bool TouchGamepad::gamepadButtonDown(int index, GamepadButton btn) const {
    if (!validGamepad(index)) return false;
    const int bi = static_cast<int>(btn);
    if (bi < 0 || bi >= static_cast<int>(GamepadButton::Count)) return false;
    return m_gamepads[index].buttons[bi];
}

bool TouchGamepad::gamepadButtonPressed(int index, GamepadButton btn) const {
    if (!validGamepad(index)) return false;
    const int bi = static_cast<int>(btn);
    if (bi < 0 || bi >= static_cast<int>(GamepadButton::Count)) return false;
    return m_gamepads[index].buttonsPressed[bi];
}

bool TouchGamepad::gamepadButtonReleased(int index, GamepadButton btn) const {
    if (!validGamepad(index)) return false;
    const int bi = static_cast<int>(btn);
    if (bi < 0 || bi >= static_cast<int>(GamepadButton::Count)) return false;
    return m_gamepads[index].buttonsReleased[bi];
}

float TouchGamepad::gamepadAxis(int index, GamepadAxis axis) const {
    if (!validGamepad(index)) return 0.0f;
    const int ai = static_cast<int>(axis);
    if (ai < 0 || ai >= static_cast<int>(GamepadAxis::Count)) return 0.0f;
    return m_gamepads[index].axes[ai];
}

// ----------------------------------------------------------------------------
// Rumble
// ----------------------------------------------------------------------------
void TouchGamepad::setRumble(int index, float low, float high, float durationSec) {
    if (!validGamepad(index)) return;
    GamepadState& g = m_gamepads[index];
    if (!g.connected) return;
    g.rumbleLow      = clampUnit(low);
    g.rumbleHigh     = clampUnit(high);
    g.rumbleDuration = durationSec > 0.0f ? durationSec : 0.0f;
}

void TouchGamepad::clearRumble(int index) {
    if (!validGamepad(index)) return;
    GamepadState& g = m_gamepads[index];
    g.rumbleLow      = 0.0f;
    g.rumbleHigh     = 0.0f;
    g.rumbleDuration = 0.0f;
}

void TouchGamepad::tickRumble(float dt) {
    if (dt <= 0.0f) return;
    for (int i = 0; i < BE_MAX_GAMEPADS; ++i) {
        GamepadState& g = m_gamepads[i];
        if (g.rumbleDuration > 0.0f) {
            g.rumbleDuration -= dt;
            if (g.rumbleDuration <= 0.0f) {
                g.rumbleDuration = 0.0f;
                g.rumbleLow      = 0.0f;
                g.rumbleHigh     = 0.0f;
            }
        }
    }
}

float TouchGamepad::rumbleLow(int index) const {
    if (!validGamepad(index)) return 0.0f;
    return m_gamepads[index].rumbleLow;
}

float TouchGamepad::rumbleHigh(int index) const {
    if (!validGamepad(index)) return 0.0f;
    return m_gamepads[index].rumbleHigh;
}

float TouchGamepad::rumbleDuration(int index) const {
    if (!validGamepad(index)) return 0.0f;
    return m_gamepads[index].rumbleDuration;
}

bool TouchGamepad::isRumbling(int index) const {
    if (!validGamepad(index)) return false;
    const GamepadState& g = m_gamepads[index];
    return g.rumbleDuration > 0.0f && (g.rumbleLow > 0.0f || g.rumbleHigh > 0.0f);
}

// ----------------------------------------------------------------------------
// Deadzone helpers
// ----------------------------------------------------------------------------
bool TouchGamepad::applyRadialDeadzone(float x, float y, float deadzone,
                                       float& outX, float& outY) {
    const float mag = std::sqrt(x * x + y * y);
    if (mag <= deadzone) {
        outX = 0.0f;
        outY = 0.0f;
        return false;
    }
    const float scale = (mag - deadzone) / (1.0f - deadzone);
    outX = (x / mag) * scale;
    outY = (y / mag) * scale;
    return true;
}

bool TouchGamepad::applyAxialDeadzone(float x, float y, float deadzone,
                                      float& outX, float& outY) {
    auto remap = [deadzone](float v) -> float {
        if (v >  deadzone) return (v - deadzone) / (1.0f - deadzone);
        if (v < -deadzone) return (v + deadzone) / (1.0f - deadzone);
        return 0.0f;
    };
    outX = clampUnit(remap(x));
    outY = clampUnit(remap(y));
    return (outX != 0.0f) || (outY != 0.0f);
}

// ----------------------------------------------------------------------------
// Frame management
// ----------------------------------------------------------------------------
void TouchGamepad::beginFrame() {
    // Nothing to do at frame start; edges are cleared by endFrame() so that
    // events arriving before the query window are still visible.
}

void TouchGamepad::endFrame(float dt) {
    m_elapsed += (dt > 0.0f ? dt : 0.0f);

    // Advance rumble timers.
    tickRumble(dt);

    // Clear edge flags and per-frame deltas. Retire slots that were released
    // this frame *after* the queries have had a chance to observe them.
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        TouchPoint& p = m_points[i];
        if (p.active && p.released) {
            clearSlot(i);
            continue;
        }
        p.pressed  = false;
        p.released = false;
        p.wasTap   = false;
        p.dx       = 0.0f;
        p.dy       = 0.0f;
        // isDrag intentionally persists while the pointer is active.
    }

    // Clear gamepad button edge flags.
    for (int i = 0; i < BE_MAX_GAMEPADS; ++i) {
        GamepadState& g = m_gamepads[i];
        std::memset(g.buttonsPressed,  0, sizeof(g.buttonsPressed));
        std::memset(g.buttonsReleased, 0, sizeof(g.buttonsReleased));
    }
}

// ----------------------------------------------------------------------------
// Reset
// ----------------------------------------------------------------------------
void TouchGamepad::reset() {
    for (int i = 0; i < BE_MAX_TOUCH_POINTS; ++i) {
        clearSlot(i);
    }
    for (int i = 0; i < BE_MAX_GAMEPADS; ++i) {
        GamepadState fresh{};
        m_gamepads[i] = fresh;
    }
    m_elapsed = 0.0f;
}

} // namespace input
} // namespace be
