#ifndef BE_RENDERING_TEXTURE_HPP
#define BE_RENDERING_TEXTURE_HPP

#include "be/rendering/gfx_backend.hpp"
#include "platform/export.h"

#include <cstdint>
#include <string>

namespace be {
namespace rendering {

struct TextureDesc {
    int width            = 0;
    int height           = 0;
    TextureFormat format = TextureFormat::RGBA8;
    TextureFilter minFilter = TextureFilter::Linear;
    TextureFilter magFilter = TextureFilter::Linear;
    TextureWrap   wrapS     = TextureWrap::Repeat;
    TextureWrap   wrapT     = TextureWrap::Repeat;
    bool generateMipmaps    = true;
};

class BE_API Texture {
public:
    Texture() = default;
    ~Texture();

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    /* Upload raw pixel data. desc.width/height/format must all be set. */
    bool createFromData(GfxBackend* backend, const void* pixels,
                        const TextureDesc& desc);

    /* Load from an image file. Built-in support: binary PPM (P6). Other
     * formats (PNG/JPG) require an external decoder linked by the caller
     * (see Rule 4). Returns false with lastError() populated otherwise. */
    bool createFromFile(GfxBackend* backend, const char* path,
                        const TextureDesc& desc);

    void destroy();

    void bind(int unit = 0) const;
    void unbind(int unit = 0) const;

    bool   isValid()  const { return m_texture != 0; }
    int    width()    const { return m_width; }
    int    height()   const { return m_height; }
    const std::string& lastError() const { return m_lastError; }

private:
    GfxBackend* m_backend = nullptr;
    uint32_t    m_texture = 0;
    int         m_width   = 0;
    int         m_height  = 0;
    std::string m_lastError;
};

} // namespace rendering
} // namespace be

#endif // BE_RENDERING_TEXTURE_HPP
