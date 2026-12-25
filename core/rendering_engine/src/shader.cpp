/* ============================================================================
 * Basicengine - rendering: shader load / compile / link / uniform setters
 * ----------------------------------------------------------------------------
 * Rule 1: no OS / JNI / Win32 / Cocoa / Metal / ObjC headers. File loading
 * uses only <fstream> and <sstream>.
 * ========================================================================== */

#include "be/rendering/shader.hpp"

#include <fstream>
#include <sstream>
#include <utility>

namespace be {
namespace rendering {

namespace {

bool readTextFile(const char* path, std::string& out, std::string& err) {
    if (!path) { err = "null path"; return false; }
    std::ifstream f(path, std::ios::in | std::ios::binary);
    if (!f.is_open()) {
        err = std::string("cannot open shader file: ") + path;
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    if (out.empty()) {
        err = std::string("empty shader file: ") + path;
        return false;
    }
    return true;
}

} // namespace

Shader::~Shader() { destroy(); }

Shader::Shader(Shader&& other) noexcept
    : m_backend(other.m_backend),
      m_program(other.m_program),
      m_lastError(std::move(other.m_lastError)) {
    other.m_backend = nullptr;
    other.m_program = 0;
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        destroy();
        m_backend   = other.m_backend;
        m_program   = other.m_program;
        m_lastError = std::move(other.m_lastError);
        other.m_backend = nullptr;
        other.m_program = 0;
    }
    return *this;
}

void Shader::destroy() {
    if (m_backend && m_program) {
        m_backend->deleteProgram(m_program);
    }
    m_program = 0;
    m_backend = nullptr;
}

bool Shader::loadFromSource(GfxBackend* backend,
                            const char* vertexSource,
                            const char* fragmentSource) {
    destroy();
    m_lastError.clear();

    if (!backend) {
        m_lastError = "null graphics backend";
        return false;
    }
    if (!vertexSource || !fragmentSource) {
        m_lastError = "null shader source";
        return false;
    }

    std::string log;
    const uint32_t vs = backend->compileShaderFromSource(
        ShaderType::Vertex, vertexSource, log);
    if (!vs) {
        m_lastError = "vertex shader compile failed: " + log;
        return false;
    }

    const uint32_t fs = backend->compileShaderFromSource(
        ShaderType::Fragment, fragmentSource, log);
    if (!fs) {
        backend->deleteShader(vs);
        m_lastError = "fragment shader compile failed: " + log;
        return false;
    }

    const uint32_t prog = backend->linkProgram(vs, fs, log);
    // GL marks attached shader objects for deferred deletion; delete now.
    backend->deleteShader(vs);
    backend->deleteShader(fs);

    if (!prog) {
        m_lastError = "program link failed: " + log;
        return false;
    }

    m_backend = backend;
    m_program = prog;
    return true;
}

bool Shader::loadFromFiles(GfxBackend* backend,
                           const char* vertexPath,
                           const char* fragmentPath) {
    destroy();             // clear previous program before re-load
    m_lastError.clear();
    std::string vsrc, fsrc, err;
    if (!readTextFile(vertexPath, vsrc, err)) {
        m_lastError = err;
        return false;
    }
    if (!readTextFile(fragmentPath, fsrc, err)) {
        m_lastError = err;
        return false;
    }
    return loadFromSource(backend, vsrc.c_str(), fsrc.c_str());
}

void Shader::bind() const {
    if (m_backend && m_program) m_backend->useProgram(m_program);
}

void Shader::unbind() const {
    if (m_backend) m_backend->useProgram(0);
}

int Shader::uniformLocation(const char* name) const {
    if (!m_backend || !m_program || !name) return -1;
    return m_backend->getUniformLocation(m_program, name);
}

void Shader::setFloat(const char* name, float v) {
    if (!m_backend) return;
    m_backend->setUniformFloat(uniformLocation(name), v);
}

void Shader::setInt(const char* name, int v) {
    if (!m_backend) return;
    m_backend->setUniformInt(uniformLocation(name), v);
}

void Shader::setVec2(const char* name, float x, float y) {
    if (!m_backend) return;
    m_backend->setUniformVec2(uniformLocation(name), x, y);
}

void Shader::setVec2(const char* name, const math::Vec2& v) {
    setVec2(name, v.x, v.y);
}

void Shader::setVec3(const char* name, float x, float y, float z) {
    if (!m_backend) return;
    m_backend->setUniformVec3(uniformLocation(name), x, y, z);
}

void Shader::setVec3(const char* name, const math::Vec3& v) {
    setVec3(name, v.x, v.y, v.z);
}

void Shader::setVec4(const char* name, float x, float y, float z, float w) {
    if (!m_backend) return;
    m_backend->setUniformVec4(uniformLocation(name), x, y, z, w);
}

void Shader::setVec4(const char* name, const math::Vec4& v) {
    setVec4(name, v.x, v.y, v.z, v.w);
}

void Shader::setMat4(const char* name, const math::Mat4& m) {
    if (!m_backend) return;
    m_backend->setUniformMat4(uniformLocation(name), m.m);
}

} // namespace rendering
} // namespace be
