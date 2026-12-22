#ifndef BE_INPUT_TOUCH_GAMEPAD_HPP
#define BE_INPUT_TOUCH_GAMEPAD_HPP

/* ============================================================================
 * Basicengine - input: touch + gamepad state accumulator
 * ----------------------------------------------------------------------------
 * Pure C++17, no OS headers (Rule 1).
 *
 * Touch
 * -----
 *   Up to BE_MAX_TOUCH_POINTS simultaneous pointers. Each pointer has a
 *   caller-supplied id (typically the OS touch id) and exposes:
 *     - position / per-frame delta
 *     - pressed / released edges
 *     - "tap" (short, near-stationary touch that ended this frame)
 *     - "drag" (movement beyond a threshold while active)
 *
 * Gamepad
 * -------
 *   Up to BE_MAX_GAMEPADS pads. Each has per-button edges and per-axis
 *   values (-1..+1 for sticks, 0..+1 for triggers).
 *
 * Deadzone helpers
 * ----------------
 *   applyRadialDeadzone (stick)
 *   applyAxialDeadzone  (D-pad / per-axis)
 *
 * Rumble
 * ------
 *   setRumble(pad, low, high, seconds). Game calls tickRumble(dt) each frame
 *   to decrement; platform polls rumbleLow/High/Duration to drive hardware.
 * ========================================================================== */

#include "be/input/input_types.hpp"
#include "platform/export.h"

#include <cstdint>

namespace be {
namespace input {

// ----------------------------------------------------------------------------
// Per-pointer state
// ----------------------------------------------------------------------------
struct TouchPoint {
    int   id      = -1;         // -1 = unused
    bool  active  = false;
    float x       = 0.0f;
    float y       = 0.0f;
    float dx      = 0.0f;       // delta since previous frame
    float dy      = 0.0f;
    float pressure = 1.0f;      // 0..1, optional

    // Edge flags (set during the frame the event occurred)
    bool  pressed  = false;     // just touched down
    bool  released = false;     // just lifted up

    // Gesture flags
    bool  wasTap   = false;     // this touch ended as a tap this frame
    bool  isDrag   = false;     // movement exceeded drag threshold while active

    // Start tracking (used for tap/drag detection)
    float startX = 0.0f;
    float startY = 0.0f;
};

// ----------------------------------------------------------------------------
// Per-gamepad state
// ----------------------------------------------------------------------------
struct GamepadState {
    bool  connected = false;
    bool  buttons[GamepadButton::Count]         = {};
    bool  buttonsPressed[GamepadButton::Count]  = {};
    bool  buttonsReleased[GamepadButton::Count] = {};
    float axes[GamepadAxis::Count]              = {};

    // Rumble request (platform reads these)
    float rumbleLow      = 0.0f;   // low-frequency motor, 0..1
    float rumbleHigh     = 0.0f;   // high-frequency motor, 0..1
    float rumbleDuration = 0.0f;   // seconds remaining
};

// ----------------------------------------------------------------------------
// Deadzone configuration (optional; helpers take raw thresholds)
// ----------------------------------------------------------------------------
struct DeadzoneConfig {
    float radial  = 0.15f;
    float axial   = 0.10f;
    float trigger = 0.05f;
};

// ----------------------------------------------------------------------------
// TouchGamepad
// ----------------------------------------------------------------------------
class BE_API TouchGamepad {
public:
    TouchGamepad();

    // ========================================================================
    // Feed: touch (platform layer)
    // ========================================================================

    // Returns the slot index (0..BE_MAX_TOUCH_POINTS-1) or -1 if full.
    int  touchDown(int pointerId, float x, float y);
    int  touchMove(int pointerId, float x, float y);
    int  touchUp  (int pointerId);
    void touchCancel(int pointerId);

    // ========================================================================
    // Query: touch
    // ========================================================================
    int touchCount() const;                        // active pointers
    const TouchPoint& touchPoint(int index) const; // index 0..count-1
    const TouchPoint* findTouch(int pointerId) const;

    // Gesture queries (see TouchPoint::wasTap / isDrag for per-pointer state)
    bool  anyTap()  const;
    bool  anyDrag() const;

    // ========================================================================
    // Feed: gamepad (platform layer)
    // ========================================================================
    void setGamepadConnected(int index, bool connected);
    void setGamepadButton(int index, GamepadButton btn, bool down);
    void setGamepadAxis(int index, GamepadAxis axis, float value);

    // ========================================================================
    // Query: gamepad
    // ========================================================================
    bool gamepadConnected(int index) const;
    const GamepadState& gamepad(int index) const;

    bool  gamepadButtonDown(int index, GamepadButton btn)     const;
    bool  gamepadButtonPressed(int index, GamepadButton btn)  const;
    bool  gamepadButtonReleased(int index, GamepadButton btn) const;
    float gamepadAxis(int index, GamepadAxis axis)            const;

    // ========================================================================
    // Rumble
    // ========================================================================
    void setRumble(int index, float low, float high, float durationSec);
    void clearRumble(int index);

    // Call each frame (with dt) to decrement remaining rumble duration.
    void tickRumble(float dt);

    // Platform polls these to drive hardware.
    float rumbleLow(int index)      const;
    float rumbleHigh(int index)     const;
    float rumbleDuration(int index) const;
    bool  isRumbling(int index)     const;

    // ========================================================================
    // Deadzone helpers (pure functions, no state)
    // ========================================================================
    // Radial (stick): remaps magnitude < deadzone to 0, rescales the rest to
    // 0..1. Returns true if the input is outside the deadzone.
    static bool applyRadialDeadzone(float x, float y, float deadzone,
                                    float& outX, float& outY);

    // Axial: applies per-axis independently, no cross-axis coupling.
    // Returns true if either axis is outside the deadzone.
    static bool applyAxialDeadzone(float x, float y, float deadzone,
                                   float& outX, float& outY);

    // ========================================================================
    // Frame management
    // ========================================================================
    void beginFrame();
    void endFrame(float dt);

    // ========================================================================
    // Reset
    // ========================================================================
    void reset();

private:
    TouchPoint  m_points[BE_MAX_TOUCH_POINTS];
    GamepadState m_gamepads[BE_MAX_GAMEPADS];

    // Gesture thresholds (tunable via setters if needed)
    float m_tapMoveThreshold  = 20.0f;   // pixels
    float m_tapMaxDuration    = 0.30f;   // seconds
    float m_dragMoveThreshold = 15.0f;   // pixels
    float m_elapsed           = 0.0f;
    float m_touchStartTime[BE_MAX_TOUCH_POINTS] = {};

    int findSlotByTouchId(int pointerId) const;
    int allocSlot();
    void clearSlot(int slot);
};

} // namespace input
} // namespace be

#endif // BE_INPUT_TOUCH_GAMEPAD_HPP
