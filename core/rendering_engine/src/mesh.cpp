/* ============================================================================
 * Basicengine - rendering: vertex / index buffer abstractions
 * ----------------------------------------------------------------------------
 * Handles VAO/VBO/IBO lifetime, attribute layout, and draw calls. Explicit
 * destroy() plus RAII destructor and move semantics.
 * ========================================================================== */

#include "be/rendering/mesh.hpp"

#include <utility>

namespace be {
namespace rendering {

namespace {

size_t indexTypeSize(DataType t) {
    switch (t) {
        case DataType::UnsignedByte:  return 1;
        case DataType::UnsignedShort: return 2;
        case DataType::UnsignedInt:   return 4;
        default:                      return 4;
    }
}

} // namespace

Mesh::~Mesh() { destroy(); }

Mesh::Mesh(Mesh&& other) noexcept
    : m_backend(other.m_backend),
      m_vao(other.m_vao),
      m_vbo(other.m_vbo),
      m_ibo(other.m_ibo),
      m_hasIndices(other.m_hasIndices),
      m_indexType(other.m_indexType),
      m_indexCount(other.m_indexCount),
      m_vertexBytes(other.m_vertexBytes),
      m_stride(other.m_stride) {
    other.m_backend     = nullptr;
    other.m_vao         = 0;
    other.m_vbo         = 0;
    other.m_ibo         = 0;
    other.m_hasIndices  = false;
    other.m_indexCount  = 0;
    other.m_vertexBytes = 0;
    other.m_stride      = 0;
}

Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if (this != &other) {
        destroy();
        m_backend     = other.m_backend;
        m_vao         = other.m_vao;
        m_vbo         = other.m_vbo;
        m_ibo         = other.m_ibo;
        m_hasIndices  = other.m_hasIndices;
        m_indexType   = other.m_indexType;
        m_indexCount  = other.m_indexCount;
        m_vertexBytes = other.m_vertexBytes;
        m_stride      = other.m_stride;

        other.m_backend     = nullptr;
        other.m_vao         = 0;
        other.m_vbo         = 0;
        other.m_ibo         = 0;
        other.m_hasIndices  = false;
        other.m_indexCount  = 0;
        other.m_vertexBytes = 0;
        other.m_stride      = 0;
    }
    return *this;
}

void Mesh::destroy() {
    if (m_backend) {
        if (m_vao) m_backend->deleteVertexArray(m_vao);
        if (m_vbo) m_backend->deleteBuffer(m_vbo);
        if (m_ibo) m_backend->deleteBuffer(m_ibo);
    }
    m_backend     = nullptr;
    m_vao         = 0;
    m_vbo         = 0;
    m_ibo         = 0;
    m_hasIndices  = false;
    m_indexCount  = 0;
    m_vertexBytes = 0;
    m_stride      = 0;
}

bool Mesh::create(GfxBackend* backend,
                  const void* vertexData, size_t vertexBytes,
                  const void* indexData,  size_t indexCount,
                  const VertexLayout& layout,
                  BufferUsage usage,
                  DataType    indexType) {
    destroy();
    if (!backend || !vertexData || vertexBytes == 0) return false;
    if (layout.stride == 0) return false;   // no valid vertex stride

    m_backend     = backend;
    m_hasIndices  = (indexData != nullptr && indexCount > 0);
    m_indexCount  = indexCount;
    m_indexType   = indexType;
    m_vertexBytes = vertexBytes;
    m_stride      = layout.stride;

    m_vao = backend->createVertexArray();
    m_vbo = backend->createBuffer();
    if (!m_vao || !m_vbo) { destroy(); return false; }

    backend->bindVertexArray(m_vao);

    backend->bindBuffer(BufferType::Vertex, m_vbo);
    backend->bufferData(BufferType::Vertex, vertexData, vertexBytes, usage);

    if (m_hasIndices) {
        m_ibo = backend->createBuffer();
        if (!m_ibo) { destroy(); return false; }
        backend->bindBuffer(BufferType::Index, m_ibo);
        const size_t indexBytes = indexTypeSize(indexType) * indexCount;
        backend->bufferData(BufferType::Index, indexData, indexBytes, usage);
    }

    for (const VertexAttribute& a : layout.attributes) {
        backend->enableVertexAttrib(a.location);
        backend->setVertexAttrib(a.location, a.components, a.type, a.normalized,
                                 static_cast<int>(layout.stride), a.offset);
    }

    // Unbind VAO first, then clear default bindings. The VAO retains its
    // recorded EBO binding internally.
    backend->bindVertexArray(0);
    backend->bindBuffer(BufferType::Vertex, 0);
    if (m_hasIndices) backend->bindBuffer(BufferType::Index, 0);

    return true;
}

bool Mesh::createNonIndexed(GfxBackend* backend,
                            const void* vertexData, size_t vertexBytes,
                            const VertexLayout& layout,
                            BufferUsage usage) {
    return create(backend, vertexData, vertexBytes, nullptr, 0, layout, usage);
}

void Mesh::bind() const {
    if (m_backend && m_vao) m_backend->bindVertexArray(m_vao);
}

void Mesh::unbind() const {
    if (m_backend) m_backend->bindVertexArray(0);
}

void Mesh::draw(DrawMode mode) const {
    if (!m_backend || !m_vao) return;
    m_backend->bindVertexArray(m_vao);
    if (m_hasIndices) {
        if (m_indexCount > 0) {
            m_backend->drawElements(mode,
                                    static_cast<int>(m_indexCount),
                                    m_indexType, 0);
        }
    } else if (m_stride > 0) {
        const int vertexCount = static_cast<int>(m_vertexBytes / m_stride);
        if (vertexCount > 0) {
            m_backend->drawArrays(mode, 0, vertexCount);
        }
    }
}

} // namespace rendering
} // namespace be
