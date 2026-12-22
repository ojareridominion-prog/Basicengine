/* ============================================================================
 * Basicengine - rendering: null backend + factory
 * ----------------------------------------------------------------------------
 * The null backend is the always-available fallback used when GL headers are
 * not present at compile time or when a headless build is requested.
 *
 * Rule 1: no OS / JNI / Win32 / Cocoa / Metal / ObjC headers.
 * ========================================================================== */

#include "be/rendering/gfx_backend.hpp"

#include <cstdint>
#include <string>

namespace be {
namespace rendering {

namespace {

class NullGfxBackend final : public GfxBackend {
public:
    const char* name()   const override { return "null"; }
    bool        isNull() const override { return true;  }

    void clearColor(float, float, float, float) override {}
    void clear(const ClearFlags&)               override {}
    void setViewport(int, int, int, int)        override {}
    void setDepthTest(bool)                     override {}
    void setBlend(bool)                         override {}

    void setPresentHook(PresentHook, void*) override {}
    void present() override {}

    uint32_t compileShaderFromSource(ShaderType, const char*,
                                     std::string& outLog) override {
        outLog.clear();
        return nextHandle();
    }
    uint32_t linkProgram(uint32_t, uint32_t, std::string& outLog) override {
        outLog.clear();
        return nextHandle();
    }
    void deleteShader(uint32_t)  override {}
    void deleteProgram(uint32_t) override {}
    void useProgram(uint32_t)    override {}

    int  getUniformLocation(uint32_t, const char*) override { return -1; }
    void setUniformFloat(int, float)             override {}
    void setUniformInt  (int, int)               override {}
    void setUniformVec2 (int, float, float)      override {}
    void setUniformVec3 (int, float, float, float) override {}
    void setUniformVec4 (int, float, float, float, float) override {}
    void setUniformMat4 (int, const float*)      override {}

    uint32_t createBuffer()           override { return nextHandle(); }
    void     deleteBuffer(uint32_t)   override {}
    void     bindBuffer(BufferType, uint32_t) override {}
    void     bufferData(BufferType, const void*, size_t, BufferUsage) override {}

    uint32_t createVertexArray()      override { return nextHandle(); }
    void     deleteVertexArray(uint32_t) override {}
    void     bindVertexArray(uint32_t)   override {}
    void     enableVertexAttrib(uint32_t) override {}
    void     setVertexAttrib(uint32_t, int, DataType, bool, int, size_t) override {}

    void drawArrays(DrawMode, int, int) override {}
    void drawElements(DrawMode, int, DataType, size_t) override {}

    uint32_t createTexture()          override { return nextHandle(); }
    void     deleteTexture(uint32_t)  override {}
    void     bindTexture(int, uint32_t) override {}
    void     textureImage2D(int, int, TextureFormat, const void*) override {}
    void     textureSetFilter(TextureFilter, TextureFilter) override {}
    void     textureSetWrap(TextureWrap, TextureWrap) override {}
    void     textureGenerateMipmaps() override {}

private:
    uint32_t nextHandle() { return ++m_counter; }
    uint32_t m_counter = 0;
};

} // namespace

GfxBackend* createGfxBackend() {
    if (GfxBackend* gl = createGLGfxBackend()) {
        return gl;
    }
    return new NullGfxBackend();
}

} // namespace rendering
} // namespace be
