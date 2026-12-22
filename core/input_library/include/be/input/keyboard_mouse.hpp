#ifndef BE_INPUT_KEYBOARD_MOUSE_HPP
#define BE_INPUT_KEYBOARD_MOUSE_HPP

/* ============================================================================
 * Basicengine - input: keyboard / mouse state accumulator
 * ----------------------------------------------------------------------------
 * Pure C++17, no OS headers (Rule 1).
 *
 * Frame contract
 * --------------
 *   1. Platform layer pumps OS events -> calls setKeyState / setMousePos /
 *      setMouseButton / addScroll as they arrive.
 *   2. Game queries keyDown / keyPressed / mouseDeltaX / etc.
 *   3. At the end of the frame the caller invokes endFrame(), which clears
 *      edge flags and per-frame deltas while preserving persistent state
 *      (key up/down, mouse position).
 *
 * Platform layer may also call reset() on focus loss to drop stale state.
 * ========================================================================== */

#include "be/input/input_types.hpp"
#include "platform/export.h"

#include <cstdint>

namespace be {
namespace input {

class BE_API KeyboardMouse {
public:
    KeyboardMouse();

    // ========================================================================
    // Feed (platform layer)
    // ========================================================================

    // ---- Keyboard ---------------------------------------------------------
    void setKeyState(Key key, bool down);
    void setKeyStateRaw(uint16_t keyCode, bool down);  // full 0..255 range

    // ---- Mouse ------------------------------------------------------------
    void setMousePos(float x, float y);
    void setMouseButton(MouseButton btn, bool down);
    void addScroll(float deltaX, float deltaY);

    // ========================================================================
    // Query (game layer)
    // ========================================================================

    // ---- Keyboard ---------------------------------------------------------
    bool keyDown(Key key)     const;   // is currently held
    bool keyPressed(Key key)  const;   // edge: transitioned up -> down
    bool keyReleased(Key key) const;   // edge: transitioned down -> up
    bool keyDownRaw(uint16_t code)    const;
    bool keyPressedRaw(uint16_t code) const;
    bool anyKeyDown() const;

    // ---- Mouse ------------------------------------------------------------
    float mouseX()       const { return m_mouseX; }
    float mouseY()       const { return m_mouseY; }
    float mouseDeltaX()  const { return m_mouseDeltaX; }
    float mouseDeltaY()  const { return m_mouseDeltaY; }

    bool mouseDown(MouseButton btn)     const;
    bool mousePressed(MouseButton btn)  const;
    bool mouseReleased(MouseButton btn) const;

    float scrollX() const { return m_scrollX; }
    float scrollY() const { return m_scrollY; }

    // ========================================================================
    // Frame management
    // ========================================================================
    void endFrame();   // clears edges / deltas, keeps persistent state

    // ========================================================================
    // Reset (platform focus loss / device lost)
    // ========================================================================
    void reset();      // clears everything including position tracking

private:
    bool m_keyDown[BE_MAX_KEYS]     = {};
    bool m_keyPressed[BE_MAX_KEYS]  = {};
    bool m_keyReleased[BE_MAX_KEYS] = {};

    bool m_btnDown[MouseButton::Count]     = {};
    bool m_btnPressed[MouseButton::Count]  = {};
    bool m_btnReleased[MouseButton::Count] = {};

    float m_mouseX       = 0.0f;
    float m_mouseY       = 0.0f;
    float m_lastMouseX   = 0.0f;
    float m_lastMouseY   = 0.0f;
    float m_mouseDeltaX  = 0.0f;
    float m_mouseDeltaY  = 0.0f;
    bool  m_hasMousePos  = false;

    float m_scrollX = 0.0f;
    float m_scrollY = 0.0f;
};

} // namespace input
} // namespace be

#endif // BE_INPUT_KEYBOARD_MOUSE_HPP
