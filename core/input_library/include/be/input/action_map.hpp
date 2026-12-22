#ifndef BE_INPUT_ACTION_MAP_HPP
#define BE_INPUT_ACTION_MAP_HPP

/* ============================================================================
 * Basicengine - input: action bindings (named actions)
 * ----------------------------------------------------------------------------
 * Maps raw inputs (keys, mouse buttons, gamepad buttons/axes, touches) to
 * named actions such as "jump", "pause", "aim", "fire".
 *
 * Each action may have multiple bindings; the action is "down" if any of
 * its bindings is active, and "value" is the max over bindings.
 *
 * Frame contract
 * --------------
 *   1. Game calls update(km, tg, dt) once per frame after the platform has
 *      fed the current input state.
 *   2. Queries: actionDown / actionPressed / actionReleased / actionValue.
 *   3. Buffered queries (for "jump buffering"): actionBuffered returns true
 *      if the action was pressed within the buffer window; consumeBuffered
 *      returns true and clears the buffer.
 * ========================================================================== */

#include "be/input/input_types.hpp"
#include "be/input/keyboard_mouse.hpp"
#include "be/input/touch_gamepad.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace be {
namespace input {

enum class BindingType : uint8_t {
    Key = 0,
    MouseButton,
    GamepadButton,
    GamepadAxis,
    Touch
};

struct ActionBinding {
    BindingType type = BindingType::Key;

    Key           key          = Key::Unknown;
    MouseButton   mouse        = MouseButton::Left;
    GamepadButton button       = GamepadButton::A;
    GamepadAxis   axis         = GamepadAxis::LeftX;

    int   gamepadIndex   = -1;     // -1 = any connected pad
    float axisThreshold  = 0.5f;   // axis-as-button threshold (post deadzone)
    float axisDirection  = 1.0f;   // +1 or -1

    int   touchSlot      = 0;      // index into TouchGamepad::touchPoint()
};

struct ActionState {
    bool  down          = false;
    bool  pressed       = false;   // edge
    bool  released      = false;   // edge
    float value         = 0.0f;    // 0..1
    float lastPressTime = -1.0e9f; // seconds since ActionMap start
};

class BE_API ActionMap {
public:
    ActionMap();

    // ========================================================================
    // Binding management
    // ========================================================================
    void bindKey          (const std::string& action, Key key);
    void bindMouse        (const std::string& action, MouseButton btn);
    void bindGamepadButton(const std::string& action, GamepadButton btn,
                           int gamepadIndex = -1);
    void bindGamepadAxis  (const std::string& action, GamepadAxis axis,
                           float threshold = 0.5f, int gamepadIndex = -1,
                           float direction = 1.0f);
    void bindTouch        (const std::string& action, int touchSlot = 0);

    void clearBindings(const std::string& action);
    void clearAll();

    // ========================================================================
    // Evaluation
    // ========================================================================
    void update(const KeyboardMouse& km, const TouchGamepad& tg, float dt);

    // ========================================================================
    // Queries
    // ========================================================================
    bool  actionDown    (const std::string& action) const;
    bool  actionPressed (const std::string& action) const;
    bool  actionReleased(const std::string& action) const;
    float actionValue   (const std::string& action) const;

    // ========================================================================
    // Buffered queries
    // ========================================================================
    void setBufferWindow(float seconds)  { m_bufferWindow = seconds; }
    float bufferWindow() const           { return m_bufferWindow; }

    // True if the action was pressed within the buffer window (does not
    // clear the buffer).
    bool actionBuffered(const std::string& action) const;

    // True if the action was pressed within the buffer window AND clears it.
    bool consumeBuffered(const std::string& action);

    // Seconds since the action was last pressed; +infinity-like if never.
    float lastPressAge(const std::string& action) const;

    // ========================================================================
    // Frame / clock
    // ========================================================================
    void beginFrame();
    void endFrame();

    float currentTime() const { return m_time; }

private:
    struct ActionData {
        std::vector<ActionBinding> bindings;
        ActionState                state;
    };

    std::unordered_map<std::string, ActionData> m_actions;
    float m_time         = 0.0f;
    float m_bufferWindow = 0.15f;

    // Evaluate a single binding against the current input.
    // Writes bitfield-like results into the provided references.
    static void evalBinding(const ActionBinding& b,
                            const KeyboardMouse& km,
                            const TouchGamepad& tg,
                            bool& outDown,
                            bool& outPressed,
                            bool& outReleased,
                            float& outValue);
};

} // namespace input
} // namespace be

#endif // BE_INPUT_ACTION_MAP_HPP
