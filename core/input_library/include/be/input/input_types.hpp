#ifndef BE_INPUT_TYPES_HPP
#define BE_INPUT_TYPES_HPP

/* ============================================================================
 * Basicengine - input: shared types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * Every other input module depends only on this header.
 *
 * The enums are used as dense array indices inside KeyboardMouse /
 * TouchGamepad, so Count must stay <= BE_MAX_KEYS / per-device limits.
 * ========================================================================== */

#include <cstdint>

namespace be {
namespace input {

constexpr int BE_MAX_KEYS         = 256;
constexpr int BE_MAX_TOUCH_POINTS = 10;
constexpr int BE_MAX_GAMEPADS     = 4;

// ----------------------------------------------------------------------------
// Key codes
// ----------------------------------------------------------------------------
// Platform layers map their native keycode to these. Unknown maps to Unknown.
enum class Key : uint16_t {
    Unknown = 0,

    // Top-row digits
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,

    // Letters
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

    // Function keys
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    // Modifiers
    LeftShift, RightShift, LeftCtrl, RightCtrl,
    LeftAlt, RightAlt, LeftSuper, RightSuper,

    // Navigation
    Up, Down, Left, Right,
    Home, End, PageUp, PageDown, Insert, Delete,

    // Editing / whitespace
    Backspace, Tab, Enter, Escape, Space,

    // Punctuation
    Minus, Equals, LeftBracket, RightBracket,
    Semicolon, Apostrophe, Grave, Backslash,
    Comma, Period, Slash,

    // Locks / misc
    CapsLock, ScrollLock, NumLock, PrintScreen, Pause,

    // Numpad
    Numpad0, Numpad1, Numpad2, Numpad3, Numpad4,
    Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
    NumpadAdd, NumpadSubtract, NumpadMultiply, NumpadDivide,
    NumpadDecimal, NumpadEnter,

    Count
};

static_assert(static_cast<int>(Key::Count) <= BE_MAX_KEYS,
              "Key enum exceeds internal key state table");

// ----------------------------------------------------------------------------
// Mouse buttons
// ----------------------------------------------------------------------------
enum class MouseButton : uint8_t {
    Left   = 0,
    Right  = 1,
    Middle = 2,
    X1     = 3,
    X2     = 4,
    Count
};

// ----------------------------------------------------------------------------
// Gamepad buttons / axes
// ----------------------------------------------------------------------------
enum class GamepadButton : uint8_t {
    A = 0, B, X, Y,
    BumperLeft, BumperRight,
    Back, Start, Guide,
    StickLeft, StickRight,
    DpadUp, DpadDown, DpadLeft, DpadRight,
    Count
};

enum class GamepadAxis : uint8_t {
    LeftX = 0, LeftY,
    RightX, RightY,
    TriggerLeft, TriggerRight,
    Count
};

} // namespace input
} // namespace be

#endif // BE_INPUT_TYPES_HPP
