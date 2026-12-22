/* ============================================================================
 * Basicengine - input: window state accumulator implementation
 * ========================================================================== */

#include "be/input/window.hpp"

namespace be {
namespace input {

Window::Window() {
    // Reflect descriptor defaults into initial state so callers can query
    // immediately after construction.
    m_state.width      = m_desc.width;
    m_state.height     = m_desc.height;
    m_state.fullscreen = m_desc.fullscreen;
    m_state.focused    = true;
    m_state.surfaceValid = false;
    m_state.shouldClose  = false;
}

void Window::setDesc(const WindowDesc& desc) {
    m_desc = desc;
    if (m_state.width == 0 && m_state.height == 0) {
        m_state.width  = desc.width;
        m_state.height = desc.height;
    }
    // Don't overwrite runtime fullscreen state on re-setDesc; the game
    // probably only wants to change title/etc.
}

void Window::requestResize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    m_pendingResize    = true;
    m_pendingResizeW   = w;
    m_pendingResizeH   = h;
}

void Window::requestFullscreen(bool full) {
    m_pendingFullscreen    = true;
    m_pendingFullscreenVal = full;
}

void Window::requestClose() {
    m_state.shouldClose = true;
}

bool Window::takeResizeRequest(int& outW, int& outH) {
    if (!m_pendingResize) return false;
    outW = m_pendingResizeW;
    outH = m_pendingResizeH;
    m_pendingResize = false;
    return true;
}

bool Window::takeFullscreenRequest(bool& outFullscreen) {
    if (!m_pendingFullscreen) return false;
    outFullscreen    = m_pendingFullscreenVal;
    m_pendingFullscreen = false;
    return true;
}

void Window::notifyResize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    m_state.width  = w;
    m_state.height = h;
    if (m_callbacks.onResize) {
        m_callbacks.onResize(m_callbacks.userData, w, h);
    }
}

void Window::notifyFocus(bool focused) {
    m_state.focused = focused;
    if (m_callbacks.onFocusChanged) {
        m_callbacks.onFocusChanged(m_callbacks.userData, focused);
    }
}

void Window::notifyCloseRequest() {
    m_state.shouldClose = true;
    if (m_callbacks.onCloseRequested) {
        m_callbacks.onCloseRequested(m_callbacks.userData);
    }
}

void Window::notifySurfaceCreated() {
    m_state.surfaceValid = true;
}

void Window::notifySurfaceDestroyed() {
    m_state.surfaceValid = false;
}

void Window::notifyFullscreen(bool full) {
    m_state.fullscreen = full;
    // If the platform reports the state we requested, the pending flag can
    // be considered satisfied even if the platform hasn't explicitly taken
    // it (defensive: avoids a stuck pending flag).
    if (m_pendingFullscreen && m_pendingFullscreenVal == full) {
        m_pendingFullscreen = false;
    }
}

void Window::onFrameBegin() {
    ++m_frameCount;
}

void Window::onFrameEnd() {
    // Reserved for future timing hooks.
}

} // namespace input
} // namespace be
