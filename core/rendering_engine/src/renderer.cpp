/* ============================================================================
 * Basicengine - rendering: frame loop / camera / projection
 * ----------------------------------------------------------------------------
 * Owns or borrows a GfxBackend. Drives clear / begin / end / present. Camera
 * matrices delegate to be::math (types.hpp, vec_mat_quat.cpp).
 * ========================================================================== */

#include "be/rendering/renderer.hpp"

namespace be {
namespace rendering {

// Default-construct with a sane 1x1 viewport so that beginFrame()'s guard is
// satisfied and projectionMatrix() never computes aspect == 0 before the
// caller (or a window notification) establishes a real viewport.
Renderer::Renderer()
    : m_viewportW(1)
    , m_viewportH(1)
{}

Renderer::~Renderer() { shutdown(); }

bool Renderer::init() {
    shutdown();
    GfxBackend* b = createGfxBackend();
    if (!b) return false;
    m_backend     = b;
    m_ownsBackend = true;
    return true;
}

bool Renderer::init(GfxBackend* externalBackend) {
    shutdown();
    if (!externalBackend) return false;
    m_backend     = externalBackend;
    m_ownsBackend = false;
    return true;
}

void Renderer::shutdown() {
    if (m_ownsBackend && m_backend) {
        delete m_backend;
    }
    m_backend     = nullptr;
    m_ownsBackend = false;
    m_inFrame     = false;
}

void Renderer::beginFrame() {
    if (!m_backend) return;
    if (m_viewportW > 0 && m_viewportH > 0) {
        m_backend->setViewport(0, 0, m_viewportW, m_viewportH);
    }
    m_backend->clearColor(m_clearColor[0], m_clearColor[1],
                          m_clearColor[2], m_clearColor[3]);
    m_inFrame = true;
}

void Renderer::endFrame() {
    m_inFrame = false;
}

void Renderer::present() {
    if (m_backend) m_backend->present();
}

void Renderer::setClearColor(float r, float g, float b, float a) {
    m_clearColor[0] = r;
    m_clearColor[1] = g;
    m_clearColor[2] = b;
    m_clearColor[3] = a;
}

void Renderer::setViewport(int x, int y, int width, int height) {
    m_viewportW = (width  > 0) ? width  : 1;
    m_viewportH = (height > 0) ? height : 1;
    if (m_backend) m_backend->setViewport(x, y, m_viewportW, m_viewportH);
}

void Renderer::setDepthTest(bool enabled) {
    if (m_backend) m_backend->setDepthTest(enabled);
}

void Renderer::setBlend(bool enabled) {
    if (m_backend) m_backend->setBlend(enabled);
}

void Renderer::clear() {
    if (!m_backend) return;
    ClearFlags flags;   // color + depth by default
    m_backend->clear(flags);
}

void Renderer::setCamera(const Camera& camera) {
    m_camera = camera;
}

math::Mat4 Renderer::viewMatrix() const {
    return m_camera.viewMatrix();
}

math::Mat4 Renderer::projectionMatrix() const {
    const float aspect = (m_viewportH > 0)
        ? static_cast<float>(m_viewportW) / static_cast<float>(m_viewportH)
        : 1.0f;
    return m_camera.projectionMatrix(aspect);
}

math::Mat4 Renderer::viewProjectionMatrix() const {
    return projectionMatrix() * viewMatrix();
}

} // namespace rendering
} // namespace be
