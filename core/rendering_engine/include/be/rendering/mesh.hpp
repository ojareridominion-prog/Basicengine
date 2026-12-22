#ifndef BE_RENDERING_MESH_HPP
#define BE_RENDERING_MESH_HPP

#include "be/rendering/gfx_backend.hpp"
#include "platform/export.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace be {
namespace rendering {

struct VertexAttribute {
    uint32_t location   = 0;
    int      components = 3;
    DataType type       = DataType::Float;
    bool     normalized = false;
    size_t   offset     = 0;
};

struct VertexLayout {
    uint32_t stride = 0;
    std::vector<VertexAttribute> attributes;
};

class BE_API Mesh {
public:
    Mesh() = default;
    ~Mesh();

    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    /* Indexed geometry upload. indexCount is number of indices (not bytes);
     * indexType determines the index byte size. */
    bool create(GfxBackend* backend,
                const void* vertexData, size_t vertexBytes,
                const void* indexData,  size_t indexCount,
                const VertexLayout& layout,
                BufferUsage usage = BufferUsage::Static,
                DataType    indexType = DataType::UnsignedInt);

    /* Convenience: non-indexed geometry. */
    bool createNonIndexed(GfxBackend* backend,
                          const void* vertexData, size_t vertexBytes,
                          const VertexLayout& layout,
                          BufferUsage usage = BufferUsage::Static);

    void destroy();

    void bind() const;
    void unbind() const;
    void draw(DrawMode mode = DrawMode::Triangles) const;

    bool   isValid()    const { return m_vao != 0; }
    bool   hasIndices() const { return m_hasIndices; }
    size_t indexCount() const { return m_indexCount; }
    size_t vertexBytes() const { return m_vertexBytes; }

private:
    GfxBackend* m_backend = nullptr;
    uint32_t    m_vao = 0;
    uint32_t    m_vbo = 0;
    uint32_t    m_ibo = 0;
    bool        m_hasIndices = false;
    DataType    m_indexType   = DataType::UnsignedInt;
    size_t      m_indexCount  = 0;
    size_t      m_vertexBytes = 0;
    uint32_t    m_stride      = 0;
};

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_MESH_HPP
