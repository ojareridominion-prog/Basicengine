#ifndef BE_RENDERING_SHADER_HPP
#define BE_RENDERING_SHADER_HPP

#include "be/rendering/gfx_backend.hpp"
#include "be/math/types.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>

namespace be {
namespace rendering {

class BE_API Shader {
public:
    Shader() = default;
    ~Shader();

    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    /* Compile + link from in-memory GLSL sources. */
    bool loadFromSource(GfxBackend* backend,
                        const char* vertexSource,
                        const char* fragmentSource);

    /* Read text files from disk (std::ifstream - no OS headers required). */
    bool loadFromFiles(GfxBackend* backend,
                       const char* vertexPath,
                       const char* fragmentPath);

    /* Explicitly release GPU resources. Called automatically by destructor
     * and by load* on re-load. */
    void destroy();

    void bind() const;
    void unbind() const;

    // ---- Uniform setters (look up by name each call) ----------------------
    void setFloat(const char* name, float v);
    void setInt  (const char* name, int v);
    void setVec2 (const char* name, float x, float y);
    void setVec2 (const char* name, const math::Vec2& v);
    void setVec3 (const char* name, float x, float y, float z);
    void setVec3 (const char* name, const math::Vec3& v);
    void setVec4 (const char* name, float x, float y, float z, float w);
    void setVec4 (const char* name, const math::Vec4& v);
    void setMat4 (const char* name, const math::Mat4& m);

    bool        isValid()   const { return m_program != 0; }
    uint32_t    program()   const { return m_program; }
    const std::string& lastError() const { return m_lastError; }

private:
    int uniformLocation(const char* name) const;

    GfxBackend*  m_backend = nullptr;
    uint32_t     m_program = 0;
    std::string  m_lastError;
};

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_SHADER_HPP
