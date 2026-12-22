/* ============================================================================
 * Basicengine - input: keyboard / mouse state accumulator implementation
 * ========================================================================== */

#include "be/input/keyboard_mouse.hpp"

#include <cstring>

namespace be {
namespace input {

namespace {

inline int keyIndex(Key k) {
    const int i = static_cast<int>(k);
    return (i >= 0 && i < BE_MAX_KEYS) ? i : 0;
}

inline int btnIndex(MouseButton b) {
    const int i = static_cast<int>(b);
    return (i >= 0 && i < static_cast<int>(MouseButton::Count)) ? i : 0;
}

inline bool validBtn(MouseButton b) {
    return static_cast<int>(b) >= 0 &&
           static_cast<int>(b) <  static_cast<int>(MouseButton::Count);
}

} // namespace

KeyboardMouse::KeyboardMouse() = default;

// ----------------------------------------------------------------------------
// Feed: keyboard
// ----------------------------------------------------------------------------
void KeyboardMouse::setKeyState(Key key, bool down) {
    const int idx = keyIndex(key);
    if (down && !m_keyDown[idx]) {
        m_keyPressed[idx] = true;
    } else if (!down && m_keyDown[idx]) {
        m_keyReleased[idx] = true;
    }
    m_keyDown[idx] = down;
}

void KeyboardMouse::setKeyStateRaw(uint16_t keyCode, bool down) {
    if (keyCode >= BE_MAX_KEYS) return;
    const int idx = static_cast<int>(keyCode);
    if (down && !m_keyDown[idx]) {
        m_keyPressed[idx] = true;
    } else if (!down && m_keyDown[idx]) {
        m_keyReleased[idx] = true;
    }
    m_keyDown[idx] = down;
}

// ----------------------------------------------------------------------------
// Feed: mouse
// ----------------------------------------------------------------------------
void KeyboardMouse::setMousePos(float x, float y) {
    if (!m_hasMousePos) {
        // First report: seed the last position so we don't emit a spurious
        // delta equal to the initial absolute position.
        m_lastMouseX  = x;
        m_lastMouseY  = y;
        m_hasMousePos = true;
    }
    m_mouseDeltaX += (x - m_lastMouseX);
    m_mouseDeltaY += (y - m_lastMouseY);
    m_lastMouseX   = x;
    m_lastMouseY   = y;
    m_mouseX       = x;
    m_mouseY       = y;
}

void KeyboardMouse::setMouseButton(MouseButton btn, bool down) {
    if (!validBtn(btn)) return;
    const int idx = btnIndex(btn);
    if (down && !m_btnDown[idx]) {
        m_btnPressed[idx] = true;
    } else if (!down && m_btnDown[idx]) {
        m_btnReleased[idx] = true;
    }
    m_btnDown[idx] = down;
}

void KeyboardMouse::addScroll(float deltaX, float deltaY) {
    m_scrollX += deltaX;
    m_scrollY += deltaY;
}

// ----------------------------------------------------------------------------
// Query: keyboard
// ----------------------------------------------------------------------------
bool KeyboardMouse::keyDown(Key key) const {
    return m_keyDown[keyIndex(key)];
}

bool KeyboardMouse::keyPressed(Key key) const {
    return m_keyPressed[keyIndex(key)];
}

bool KeyboardMouse::keyReleased(Key key) const {
    return m_keyReleased[keyIndex(key)];
}

bool KeyboardMouse::keyDownRaw(uint16_t code) const {
    if (code >= BE_MAX_KEYS) return false;
    return m_keyDown[code];
}

bool KeyboardMouse::keyPressedRaw(uint16_t code) const {
    if (code >= BE_MAX_KEYS) return false;
    return m_keyPressed[code];
}

bool KeyboardMouse::anyKeyDown() const {
    for (int i = 0; i < BE_MAX_KEYS; ++i) {
        if (m_keyDown[i]) return true;
    }
    return false;
}

// ----------------------------------------------------------------------------
// Query: mouse
// ----------------------------------------------------------------------------
bool KeyboardMouse::mouseDown(MouseButton btn) const {
    if (!validBtn(btn)) return false;
    return m_btnDown[btnIndex(btn)];
}

bool KeyboardMouse::mousePressed(MouseButton btn) const {
    if (!validBtn(btn)) return false;
    return m_btnPressed[btnIndex(btn)];
}

bool KeyboardMouse::mouseReleased(MouseButton btn) const {
    if (!validBtn(btn)) return false;
    return m_btnReleased[btnIndex(btn)];
}

// ----------------------------------------------------------------------------
// Frame management
// ----------------------------------------------------------------------------
void KeyboardMouse::endFrame() {
    // Clear edge flags.
    for (int i = 0; i < BE_MAX_KEYS; ++i) {
        m_keyPressed[i]  = false;
        m_keyReleased[i] = false;
    }
    for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i) {
        m_btnPressed[i]  = false;
        m_btnReleased[i] = false;
    }

    // Clear per-frame deltas but keep last mouse position so next frame's
    // setMousePos continues computing delta correctly.
    m_mouseDeltaX = 0.0f;
    m_mouseDeltaY = 0.0f;
    m_scrollX     = 0.0f;
    m_scrollY     = 0.0f;
}

// ----------------------------------------------------------------------------
// Reset
// ----------------------------------------------------------------------------
void KeyboardMouse::reset() {
    std::memset(m_keyDown,      0, sizeof(m_keyDown));
    std::memset(m_keyPressed,   0, sizeof(m_keyPressed));
    std::memset(m_keyReleased,  0, sizeof(m_keyReleased));
    std::memset(m_btnDown,      0, sizeof(m_btnDown));
    std::memset(m_btnPressed,   0, sizeof(m_btnPressed));
    std::memset(m_btnReleased,  0, sizeof(m_btnReleased));

    m_mouseX      = 0.0f;
    m_mouseY      = 0.0f;
    m_lastMouseX  = 0.0f;
    m_lastMouseY  = 0.0f;
    m_mouseDeltaX = 0.0f;
    m_mouseDeltaY = 0.0f;
    m_hasMousePos = false;
    m_scrollX     = 0.0f;
    m_scrollY     = 0.0f;
}

} // namespace input
} // namespace be
