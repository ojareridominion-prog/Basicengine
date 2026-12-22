#ifndef BE_RENDERING_GFX_BACKEND_HPP
#define BE_RENDERING_GFX_BACKEND_HPP

/* ============================================================================
 * Basicengine - rendering: graphics backend interface
 * ----------------------------------------------------------------------------
 * Abstracts all GPU calls behind a pure-virtual interface. Two implementations:
 *   - GLGfxBackend   (OpenGL / GLES 3.x, compiled when headers are available)
 *   - NullGfxBackend (headless / no-op fallback, always available)
 *
 * Rule 1: this header and its implementations include NO OS, JNI, Win32,
 * Cocoa, Metal, or Objective-C headers. GL headers are conditionally included
 * in the implementation TU only when __has_include detects them.
 *
 * Rule 2: createGfxBackend() is a public entry point and carries BE_API.
 * ========================================================================== */

#include "be/rendering/gfx_types.hpp"
#include "platform/export.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace be {
namespace rendering {

class GfxBackend {
public:
    using PresentHook = void (*)(void* userData);

    virtual ~GfxBackend() = default;

    virtual const char* name() const = 0;
    virtual bool        isNull() const = 0;

    // ---- Frame / state ----------------------------------------------------
    virtual void clearColor(float r, float g, float b, float a) = 0;
    virtual void clear(const ClearFlags& flags) = 0;
    virtual void setViewport(int x, int y, int width, int height) = 0;
    virtual void setDepthTest(bool enabled) = 0;
    virtual void setBlend(bool enabled) = 0;

    // Hook for the platform layer to swap buffers. null backend: no-op.
    virtual void setPresentHook(PresentHook hook, void* userData) = 0;
    virtual void present() = 0;

    // ---- Shaders ----------------------------------------------------------
    virtual uint32_t compileShaderFromSource(ShaderType type, const char* src,
                                             std::string& outLog) = 0;
    virtual uint32_t linkProgram(uint32_t vertexShader, uint32_t fragmentShader,
                                 std::string& outLog) = 0;
    virtual void deleteShader(uint32_t shader) = 0;
    virtual void deleteProgram(uint32_t program) = 0;
    virtual void useProgram(uint32_t program) = 0;

    // ---- Uniforms ---------------------------------------------------------
    virtual int  getUniformLocation(uint32_t program, const char* name) = 0;
    virtual void setUniformFloat(int loc, float v) = 0;
    virtual void setUniformInt(int loc, int v) = 0;
    virtual void setUniformVec2(int loc, float x, float y) = 0;
    virtual void setUniformVec3(int loc, float x, float y, float z) = 0;
    virtual void setUniformVec4(int loc, float x, float y, float z, float w) = 0;
    virtual void setUniformMat4(int loc, const float* m16) = 0;

    // ---- Buffers / VAOs ---------------------------------------------------
    virtual uint32_t createBuffer() = 0;
    virtual void     deleteBuffer(uint32_t buffer) = 0;
    virtual void     bindBuffer(BufferType type, uint32_t buffer) = 0;
    virtual void     bufferData(BufferType type, const void* data,
                                size_t bytes, BufferUsage usage) = 0;

    virtual uint32_t createVertexArray() = 0;
    virtual void     deleteVertexArray(uint32_t vao) = 0;
    virtual void     bindVertexArray(uint32_t vao) = 0;
    virtual void     enableVertexAttrib(uint32_t location) = 0;
    virtual void     setVertexAttrib(uint32_t location, int components,
                                     DataType type, bool normalized,
                                     int stride, size_t offset) = 0;

    virtual void drawArrays(DrawMode mode, int first, int count) = 0;
    virtual void drawElements(DrawMode mode, int count, DataType indexType,
                              size_t byteOffset) = 0;

    // ---- Textures ---------------------------------------------------------
    virtual uint32_t createTexture() = 0;
    virtual void     deleteTexture(uint32_t texture) = 0;
    virtual void     bindTexture(int unit, uint32_t texture) = 0;
    virtual void     textureImage2D(int width, int height, TextureFormat format,
                                    const void* pixels) = 0;
    virtual void     textureSetFilter(TextureFilter minFilter,
                                      TextureFilter magFilter) = 0;
    virtual void     textureSetWrap(TextureWrap wrapS, TextureWrap wrapT) = 0;
    virtual void     textureGenerateMipmaps() = 0;
};

/* Public factory (Rule 2). Prefers GL when available; otherwise returns the
 * null backend. Caller owns the returned pointer. */
BE_API GfxBackend* createGfxBackend();

/* Internal: defined in gfx_gl.cpp. Returns nullptr when GL headers are not
 * available at compile time. */
GfxBackend* createGLGfxBackend();

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_GFX_BACKEND_HPP
