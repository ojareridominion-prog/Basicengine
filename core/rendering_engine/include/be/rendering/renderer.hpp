#ifndef BE_RENDERING_RENDERER_HPP
#define BE_RENDERING_RENDERER_HPP

#include "be/rendering/gfx_backend.hpp"
#include "be/math/types.hpp"
#include "platform/export.h"

namespace be {
namespace rendering {

struct Camera {
    math::Vec3 position{ 0.0f, 0.0f,  5.0f };
    math::Vec3 target  { 0.0f, 0.0f,  0.0f };
    math::Vec3 up      { 0.0f, 1.0f,  0.0f };
    float fovYDegrees  = 60.0f;
    float nearZ        = 0.1f;
    float farZ         = 100.0f;

    math::Mat4 viewMatrix() const {
        return math::lookAt(position, target, up);
    }
    math::Mat4 projectionMatrix(float aspect) const {
        return math::perspective(math::radians(fovYDegrees), aspect, nearZ, farZ);
    }
};

class BE_API Renderer {
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /* Create and own the default backend (GL if available, else null). */
    bool init();

    /* Use an externally-owned backend (caller retains ownership). */
    bool init(GfxBackend* externalBackend);

    void shutdown();

    void beginFrame();
    void endFrame();
    void present();

    void setClearColor(float r, float g, float b, float a);
    void setViewport(int x, int y, int width, int height);
    void setDepthTest(bool enabled);
    void setBlend(bool enabled);
    void clear();

    void setCamera(const Camera& camera);
    const Camera& camera() const { return m_camera; }

    math::Mat4 viewMatrix() const;
    math::Mat4 projectionMatrix() const;
    math::Mat4 viewProjectionMatrix() const;

    int viewportWidth()  const { return m_viewportW; }
    int viewportHeight() const { return m_viewportH; }

    GfxBackend* backend()       const { return m_backend; }
    bool        isInitialized() const { return m_backend != nullptr; }

private:
    GfxBackend* m_backend       = nullptr;
    bool        m_ownsBackend   = false;
    Camera      m_camera;
    float       m_clearColor[4] = { 0.1f, 0.1f, 0.15f, 1.0f };
    int         m_viewportW     = 0;
    int         m_viewportH     = 1;
    bool        m_inFrame       = false;
};

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_RENDERER_HPP
