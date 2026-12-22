#ifndef BE_INPUT_WINDOW_HPP
#define BE_INPUT_WINDOW_HPP

/* ============================================================================
 * Basicengine - input: window descriptor / state accumulator
 * ----------------------------------------------------------------------------
 * The Window object is a pure state holder. It does NOT call into any OS API.
 *
 * Division of labour:
 *   - Game  ->  Window : setDesc(), requestResize(), requestFullscreen(),
 *                        requestClose(), onFrameBegin() / onFrameEnd()
 *   - Platform -> Window : notifyResize(), notifyFocus(),
 *                          notifySurfaceCreated(), notifySurfaceDestroyed(),
 *                          notifyFullscreen(), notifyCloseRequest()
 *   - Platform polls  : hasResizeRequest() / takeResizeRequest(),
 *                       hasFullscreenRequest() / takeFullscreenRequest(),
 *                       shouldClose()
 * ========================================================================== */

#include "platform/export.h"

#include <cstdint>
#include <string>

namespace be {
namespace input {

// ----------------------------------------------------------------------------
// Window descriptor (passed by the game at startup)
// ----------------------------------------------------------------------------
struct WindowDesc {
    std::string title   = "Basicengine";
    int         width   = 1280;
    int         height  = 720;
    bool        fullscreen = false;
    bool        resizable  = true;
    bool        vsync      = true;
    int         samples    = 0;         // MSAA sample count (0 = disabled)
};

struct WindowSize {
    int width  = 0;
    int height = 0;
};

// ----------------------------------------------------------------------------
// Optional callbacks the game can register for immediate notification.
// Polling shouldClose() / size() also works; callbacks are a convenience.
// ----------------------------------------------------------------------------
struct WindowCallbacks {
    void (*onResize)(void* userData, int w, int h)      = nullptr;
    void (*onFocusChanged)(void* userData, bool focus)   = nullptr;
    void (*onCloseRequested)(void* userData)             = nullptr;
    void* userData = nullptr;
};

// ----------------------------------------------------------------------------
// Window
// ----------------------------------------------------------------------------
class BE_API Window {
public:
    Window();

    // ---- Configuration ----------------------------------------------------
    void              setDesc(const WindowDesc& desc);
    const WindowDesc& desc() const { return m_desc; }

    // ---- Game -> platform requests ---------------------------------------
    // These set pending flags the platform layer consumes each frame.
    void requestResize(int w, int h);
    void requestFullscreen(bool full);
    void requestClose();

    // ---- Queries ----------------------------------------------------------
    WindowSize size()           const { return { m_state.width, m_state.height }; }
    int        width()          const { return m_state.width; }
    int        height()         const { return m_state.height; }
    bool       isFullscreen()   const { return m_state.fullscreen; }
    bool       isFocused()      const { return m_state.focused; }
    bool       surfaceValid()   const { return m_state.surfaceValid; }
    bool       shouldClose()    const { return m_state.shouldClose; }

    // ---- Pending request consumption (platform layer) ---------------------
    bool hasResizeRequest()     const { return m_pendingResize; }
    bool takeResizeRequest(int& outW, int& outH);

    bool hasFullscreenRequest() const { return m_pendingFullscreen; }
    bool takeFullscreenRequest(bool& outFullscreen);

    // ---- Platform -> Window notifications --------------------------------
    void notifyResize(int w, int h);
    void notifyFocus(bool focused);
    void notifyCloseRequest();
    void notifySurfaceCreated();
    void notifySurfaceDestroyed();
    void notifyFullscreen(bool full);

    // ---- Frame lifecycle --------------------------------------------------
    // Called by the game loop (or the platform bridge) at each frame boundary.
    void onFrameBegin();
    void onFrameEnd();

    // ---- Callbacks --------------------------------------------------------
    void setCallbacks(const WindowCallbacks& cb) { m_callbacks = cb; }

private:
    WindowDesc     m_desc;
    WindowCallbacks m_callbacks;

    // Reported (actual) state
    struct State {
        int  width        = 0;
        int  height       = 0;
        bool fullscreen   = false;
        bool focused      = true;
        bool surfaceValid = false;
        bool shouldClose  = false;
    } m_state;

    // Pending requests
    bool m_pendingResize        = false;
    int  m_pendingResizeW       = 0;
    int  m_pendingResizeH       = 0;
    bool m_pendingFullscreen    = false;
    bool m_pendingFullscreenVal = false;

    // Frame tracking (informational; reserved for future timing hooks)
    uint64_t m_frameCount = 0;
};

} // namespace input
} // namespace be

#endif // BE_INPUT_WINDOW_HPP
