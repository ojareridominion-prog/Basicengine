#ifndef BE_RENDERING_GFX_TYPES_HPP
#define BE_RENDERING_GFX_TYPES_HPP

/* ============================================================================
 * Basicengine - rendering: shared graphics types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers (Rule 1).
 * These enums decouple core rendering code from the backend (GL/GLES/null).
 * ========================================================================== */

#include <cstdint>

namespace be {
namespace rendering {

enum class BufferType : uint32_t {
    Vertex = 0,
    Index
};

enum class BufferUsage : uint32_t {
    Static = 0,
    Dynamic,
    Stream
};

enum class ShaderType : uint32_t {
    Vertex = 0,
    Fragment
};

enum class DrawMode : uint32_t {
    Points = 0,
    Lines,
    LineStrip,
    LineLoop,
    Triangles,
    TriangleStrip,
    TriangleFan
};

enum class DataType : uint32_t {
    Float = 0,
    UnsignedByte,
    UnsignedShort,
    UnsignedInt,
    Byte,
    Short,
    Int
};

enum class TextureFormat : uint32_t {
    RGBA8 = 0,
    RGB8,
    R8,
    R32F,
    Depth24Stencil8
};

enum class TextureFilter : uint32_t {
    Nearest = 0,
    Linear
};

enum class TextureWrap : uint32_t {
    Repeat = 0,
    ClampToEdge,
    MirroredRepeat
};

struct ClearFlags {
    bool color   = true;
    bool depth   = true;
    bool stencil = false;
};

constexpr int BE_MAX_VERTEX_ATTRIBS = 16;

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_GFX_TYPES_HPP
