/* ============================================================================
 * Basicengine - rendering: OpenGL / GLES 3.x backend
 * ----------------------------------------------------------------------------
 * Compiled only when GL headers are detectable via __has_include. Otherwise
 * createGLGfxBackend() returns nullptr and the null backend is used.
 *
 * Rule 1 compliance: we include only GL headers (<GLES3/gl3.h> or <GL/gl.h>),
 * never any OS / JNI / Win32 / Cocoa / Metal / ObjC headers. Linking of the
 * GL library is a platform responsibility (see CMakeLists.txt for Android).
 * ========================================================================== */

#include "be/rendering/gfx_backend.hpp"

#include <cstdint>
#include <string>

/* ---- Conditional GL header detection ------------------------------------ */
#if defined(__has_include)
#  if __has_include(<GLES3/gl3.h>)
#    include <GLES3/gl3.h>
#    define BE_HAVE_GL_BACKEND 1
#  elif __has_include(<GL/gl.h>)
#    ifndef GL_GLEXT_PROTOTYPES
#      define GL_GLEXT_PROTOTYPES 1
#    endif
#    include <GL/gl.h>
#    define BE_HAVE_GL_BACKEND 1
#  endif
#endif

namespace be {
namespace rendering {

#ifdef BE_HAVE_GL_BACKEND

namespace {

GLenum toGLBufferType(BufferType t) {
    switch (t) {
        case BufferType::Vertex: return GL_ARRAY_BUFFER;
        case BufferType::Index:  return GL_ELEMENT_ARRAY_BUFFER;
    }
    return GL_ARRAY_BUFFER;
}

GLenum toGLUsage(BufferUsage u) {
    switch (u) {
        case BufferUsage::Static:  return GL_STATIC_DRAW;
        case BufferUsage::Dynamic: return GL_DYNAMIC_DRAW;
        case BufferUsage::Stream:  return GL_STREAM_DRAW;
    }
    return GL_STATIC_DRAW;
}

GLenum toGLShaderType(ShaderType t) {
    return (t == ShaderType::Vertex) ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER;
}

GLenum toGLDrawMode(DrawMode m) {
    switch (m) {
        case DrawMode::Points:        return GL_POINTS;
        case DrawMode::Lines:         return GL_LINES;
        case DrawMode::LineStrip:     return GL_LINE_STRIP;
        case DrawMode::LineLoop:      return GL_LINE_LOOP;
        case DrawMode::Triangles:     return GL_TRIANGLES;
        case DrawMode::TriangleStrip: return GL_TRIANGLE_STRIP;
        case DrawMode::TriangleFan:   return GL_TRIANGLE_FAN;
    }
    return GL_TRIANGLES;
}

GLenum toGLDataType(DataType t) {
    switch (t) {
        case DataType::Float:         return GL_FLOAT;
        case DataType::UnsignedByte:  return GL_UNSIGNED_BYTE;
        case DataType::UnsignedShort: return GL_UNSIGNED_SHORT;
        case DataType::UnsignedInt:   return GL_UNSIGNED_INT;
        case DataType::Byte:          return GL_BYTE;
        case DataType::Short:         return GL_SHORT;
        case DataType::Int:           return GL_INT;
    }
    return GL_FLOAT;
}

GLenum toGLInternalFormat(TextureFormat f) {
    switch (f) {
        case TextureFormat::RGBA8:           return GL_RGBA8;
        case TextureFormat::RGB8:            return GL_RGB8;
        case TextureFormat::R8:              return GL_R8;
        case TextureFormat::R32F:            return GL_R32F;
        case TextureFormat::Depth24Stencil8: return GL_DEPTH24_STENCIL8;
    }
    return GL_RGBA8;
}

GLenum toGLBaseFormat(TextureFormat f) {
    switch (f) {
        case TextureFormat::RGBA8:           return GL_RGBA;
        case TextureFormat::RGB8:            return GL_RGB;
        case TextureFormat::R8:              return GL_RED;
        case TextureFormat::R32F:            return GL_RED;
        case TextureFormat::Depth24Stencil8: return GL_DEPTH_STENCIL;
    }
    return GL_RGBA;
}

GLenum toGLDataTypeForFormat(TextureFormat f) {
    switch (f) {
        case TextureFormat::R32F:            return GL_FLOAT;
        case TextureFormat::Depth24Stencil8: return GL_UNSIGNED_INT_24_8;
        default:                             return GL_UNSIGNED_BYTE;
    }
}

GLint toGLFilter(TextureFilter f) {
    return (f == TextureFilter::Nearest) ? GL_NEAREST : GL_LINEAR;
}

GLint toGLWrap(TextureWrap w) {
    switch (w) {
        case TextureWrap::Repeat:         return GL_REPEAT;
        case TextureWrap::ClampToEdge:    return GL_CLAMP_TO_EDGE;
        case TextureWrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
    }
    return GL_REPEAT;
}

class GLGfxBackend final : public GfxBackend {
public:
    const char* name()   const override { return "opengl"; }
    bool        isNull() const override { return false; }

    void clearColor(float r, float g, float b, float a) override {
        glClearColor(r, g, b, a);
    }

    void clear(const ClearFlags& flags) override {
        GLbitfield mask = 0;
        if (flags.color)   mask |= GL_COLOR_BUFFER_BIT;
        if (flags.depth)   mask |= GL_DEPTH_BUFFER_BIT;
        if (flags.stencil) mask |= GL_STENCIL_BUFFER_BIT;
        if (mask) glClear(mask);
    }

    void setViewport(int x, int y, int width, int height) override {
        glViewport(x, y, width, height);
    }

    void setDepthTest(bool enabled) override {
        if (enabled) glEnable(GL_DEPTH_TEST);
        else         glDisable(GL_DEPTH_TEST);
    }

    void setBlend(bool enabled) override {
        if (enabled) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
    }

    void setPresentHook(PresentHook hook, void* userData) override {
        m_presentHook     = hook;
        m_presentUserData = userData;
    }

    void present() override {
        if (m_presentHook) m_presentHook(m_presentUserData);
    }

    uint32_t compileShaderFromSource(ShaderType type, const char* src,
                                     std::string& outLog) override {
        GLuint sh = glCreateShader(toGLShaderType(type));
        if (!sh) {
            outLog = "glCreateShader returned 0";
            return 0;
        }
        glShaderSource(sh, 1, &src, nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            outLog = shaderLog(sh);
            glDeleteShader(sh);
            return 0;
        }
        outLog.clear();
        return sh;
    }

    uint32_t linkProgram(uint32_t vs, uint32_t fs,
                         std::string& outLog) override {
        GLuint prog = glCreateProgram();
        if (!prog) {
            outLog = "glCreateProgram returned 0";
            return 0;
        }
        if (vs) glAttachShader(prog, vs);
        if (fs) glAttachShader(prog, fs);
        glLinkProgram(prog);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) {
            outLog = programLog(prog);
            glDeleteProgram(prog);
            return 0;
        }
        outLog.clear();
        return prog;
    }

    void deleteShader(uint32_t shader) override {
        if (shader) glDeleteShader(shader);
    }

    void deleteProgram(uint32_t program) override {
        if (program) glDeleteProgram(program);
    }

    void useProgram(uint32_t program) override {
        glUseProgram(program);
    }

    int getUniformLocation(uint32_t program, const char* name) override {
        return glGetUniformLocation(program, name);
    }

    void setUniformFloat(int loc, float v) override {
        if (loc >= 0) glUniform1f(loc, v);
    }
    void setUniformInt(int loc, int v) override {
        if (loc >= 0) glUniform1i(loc, v);
    }
    void setUniformVec2(int loc, float x, float y) override {
        if (loc >= 0) glUniform2f(loc, x, y);
    }
    void setUniformVec3(int loc, float x, float y, float z) override {
        if (loc >= 0) glUniform3f(loc, x, y, z);
    }
    void setUniformVec4(int loc, float x, float y, float z, float w) override {
        if (loc >= 0) glUniform4f(loc, x, y, z, w);
    }
    void setUniformMat4(int loc, const float* m16) override {
        if (loc >= 0) glUniformMatrix4fv(loc, 1, GL_FALSE, m16);
    }

    uint32_t createBuffer() override {
        GLuint b = 0;
        glGenBuffers(1, &b);
        return b;
    }
    void deleteBuffer(uint32_t buffer) override {
        if (buffer) { GLuint b = buffer; glDeleteBuffers(1, &b); }
    }
    void bindBuffer(BufferType type, uint32_t buffer) override {
        glBindBuffer(toGLBufferType(type), buffer);
    }
    void bufferData(BufferType type, const void* data, size_t bytes,
                    BufferUsage usage) override {
        glBufferData(toGLBufferType(type),
                     static_cast<GLsizeiptr>(bytes),
                     data, toGLUsage(usage));
    }

    uint32_t createVertexArray() override {
        GLuint v = 0;
        glGenVertexArrays(1, &v);
        return v;
    }
    void deleteVertexArray(uint32_t vao) override {
        if (vao) { GLuint v = vao; glDeleteVertexArrays(1, &v); }
    }
    void bindVertexArray(uint32_t vao) override {
        glBindVertexArray(vao);
    }
    void enableVertexAttrib(uint32_t location) override {
        glEnableVertexAttribArray(location);
    }
    void setVertexAttrib(uint32_t location, int components, DataType type,
                         bool normalized, int stride, size_t offset) override {
        glVertexAttribPointer(
            location, components, toGLDataType(type),
            normalized ? GL_TRUE : GL_FALSE, stride,
            reinterpret_cast<const void*>(offset));
    }

    void drawArrays(DrawMode mode, int first, int count) override {
        glDrawArrays(toGLDrawMode(mode), first, count);
    }
    void drawElements(DrawMode mode, int count, DataType indexType,
                      size_t byteOffset) override {
        glDrawElements(toGLDrawMode(mode), count,
                       toGLDataType(indexType),
                       reinterpret_cast<const void*>(byteOffset));
    }

    uint32_t createTexture() override {
        GLuint t = 0;
        glGenTextures(1, &t);
        return t;
    }
    void deleteTexture(uint32_t texture) override {
        if (texture) { GLuint t = texture; glDeleteTextures(1, &t); }
    }
    void bindTexture(int unit, uint32_t texture) override {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, texture);
    }
    void textureImage2D(int width, int height, TextureFormat format,
                        const void* pixels) override {
        glTexImage2D(GL_TEXTURE_2D, 0,
                     toGLInternalFormat(format), width, height, 0,
                     toGLBaseFormat(format),
                     toGLDataTypeForFormat(format), pixels);
    }
    void textureSetFilter(TextureFilter minF, TextureFilter magF) override {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, toGLFilter(minF));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, toGLFilter(magF));
    }
    void textureSetWrap(TextureWrap s, TextureWrap t) override {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, toGLWrap(s));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, toGLWrap(t));
    }
    void textureGenerateMipmaps() override {
        glGenerateMipmap(GL_TEXTURE_2D);
    }

private:
    static std::string shaderLog(GLuint sh) {
        GLint len = 0;
        glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
        if (len <= 0) return {};
        std::string out(static_cast<size_t>(len), '\0');
        glGetShaderInfoLog(sh, len, nullptr, out.data());
        if (!out.empty() && out.back() == '\0') out.pop_back();
        return out;
    }
    static std::string programLog(GLuint prog) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        if (len <= 0) return {};
        std::string out(static_cast<size_t>(len), '\0');
        glGetProgramInfoLog(prog, len, nullptr, out.data());
        if (!out.empty() && out.back() == '\0') out.pop_back();
        return out;
    }

    PresentHook m_presentHook     = nullptr;
    void*       m_presentUserData = nullptr;
};

} // namespace

#endif // BE_HAVE_GL_BACKEND

GfxBackend* createGLGfxBackend() {
#ifdef BE_HAVE_GL_BACKEND
    return new GLGfxBackend();
#else
    return nullptr;
#endif
}

} // namespace rendering
} // namespace be
