/* ============================================================================
 * Basicengine - rendering: texture upload / sampling state / cleanup
 * ----------------------------------------------------------------------------
 * Supports raw pixel data and binary PPM (P6) files out of the box. PNG/JPG
 * require an external decoder (Rule 4: optional third-party dependency).
 * ========================================================================== */

#include "be/rendering/texture.hpp"

#include <cstdint>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace be {
namespace rendering {

namespace {

bool readWholeFile(const char* path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const auto size = f.tellg();
    if (size < 0) return false;
    f.seekg(0);
    out.resize(static_cast<size_t>(size));
    f.read(reinterpret_cast<char*>(out.data()), size);
    return f.gcount() == size;
}

// Minimal PPM P6 (binary RGB) decoder. Returns false on anything else.
bool decodePPM(const std::vector<uint8_t>& data,
               int& w, int& h, std::vector<uint8_t>& pixels) {
    size_t pos = 0;
    auto skipWS = [&]() {
        while (pos < data.size()) {
            const uint8_t c = data[pos];
            if (c == '#') {
                while (pos < data.size() && data[pos] != '\n') ++pos;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++pos; continue; }
            break;
        }
    };
    auto readInt = [&](int& out) -> bool {
        skipWS();
        if (pos >= data.size()) return false;
        int v = 0;
        bool any = false;
        while (pos < data.size() && data[pos] >= '0' && data[pos] <= '9') {
            v = v * 10 + (data[pos] - '0');
            ++pos;
            any = true;
        }
        if (!any) return false;
        out = v;
        return true;
    };

    skipWS();
    if (pos + 1 >= data.size() || data[pos] != 'P' || data[pos + 1] != '6') {
        return false;
    }
    pos += 2;

    int maxVal = 0;
    if (!readInt(w))      return false;
    if (!readInt(h))      return false;
    if (!readInt(maxVal)) return false;
    if (maxVal != 255)    return false;
    if (w <= 0 || h <= 0) return false;

    // Skip any trailing whitespace after maxval. Some tools emit CRLF.
    while (pos < data.size() &&
           (data[pos] == ' ' || data[pos] == '\t' ||
            data[pos] == '\n' || data[pos] == '\r')) {
        ++pos;
    }
    if (pos >= data.size()) return false;

    // Reject huge/malicious headers before allocating.
    constexpr size_t MAX_PIXELS = 64u * 1024u * 1024u;
    const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (pixelCount > MAX_PIXELS) return false;

    const size_t total = pixelCount * 3u;
    if (pos > data.size() || total > data.size() - pos) return false;

    // Raw data starts at pos now.
    pixels.assign(data.begin() + static_cast<std::ptrdiff_t>(pos),
                  data.begin() + static_cast<std::ptrdiff_t>(pos + total));
    return true;
}

} // namespace

Texture::~Texture() { destroy(); }

Texture::Texture(Texture&& other) noexcept
    : m_backend(other.m_backend),
      m_texture(other.m_texture),
      m_width(other.m_width),
      m_height(other.m_height),
      m_lastError(std::move(other.m_lastError)) {
    other.m_backend = nullptr;
    other.m_texture = 0;
    other.m_width   = 0;
    other.m_height  = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        destroy();
        m_backend   = other.m_backend;
        m_texture   = other.m_texture;
        m_width     = other.m_width;
        m_height    = other.m_height;
        m_lastError = std::move(other.m_lastError);

        other.m_backend = nullptr;
        other.m_texture = 0;
        other.m_width   = 0;
        other.m_height  = 0;
    }
    return *this;
}

void Texture::destroy() {
    if (m_backend && m_texture) {
        m_backend->deleteTexture(m_texture);
    }
    m_texture = 0;
    m_backend = nullptr;
    m_width   = 0;
    m_height  = 0;
}

bool Texture::createFromData(GfxBackend* backend, const void* pixels,
                             const TextureDesc& desc) {
    destroy();
    m_lastError.clear();
    if (!backend || !pixels || desc.width <= 0 || desc.height <= 0) {
        m_lastError = "invalid texture arguments";
        return false;
    }

    m_texture = backend->createTexture();
    if (!m_texture) {
        m_lastError = "backend failed to create texture";
        return false;
    }

    m_backend = backend;
    m_width   = desc.width;
    m_height  = desc.height;

    // Use a scratch texture unit so the upload path does not disturb the
    // caller's active unit 0 binding. This assumes callers do not rely on
    // texture unit 15 being untouched; that is extremely rare.
    constexpr int SCRATCH_UNIT = 15;

    backend->bindTexture(SCRATCH_UNIT, m_texture);
    backend->textureImage2D(desc.width, desc.height, desc.format, pixels);
    backend->textureSetFilter(desc.minFilter, desc.magFilter);
    backend->textureSetWrap(desc.wrapS, desc.wrapT);
    if (desc.generateMipmaps) {
        backend->textureGenerateMipmaps();
    }
    backend->bindTexture(SCRATCH_UNIT, 0);   // unbind scratch
    return true;
}

bool Texture::createFromFile(GfxBackend* backend, const char* path,
                             const TextureDesc& desc) {
    destroy();
    m_lastError.clear();
    if (!backend || !path) {
        m_lastError = "null backend or path";
        return false;
    }

    std::vector<uint8_t> fileData;
    if (!readWholeFile(path, fileData)) {
        m_lastError = std::string("cannot read texture file: ") + path;
        return false;
    }

    int w = 0, h = 0;
    std::vector<uint8_t> pixels;
    if (!decodePPM(fileData, w, h, pixels)) {
        m_lastError = std::string("unsupported image format: ") + path +
                      " (built-in decoder supports PPM P6 only; "
                      "link an external PNG/JPG decoder for other formats)";
        return false;
    }

    TextureDesc d = desc;
    d.width  = w;
    d.height = h;
    // PPM P6 provides 8-bit RGB only; we always upload as RGB8 regardless of
    // caller desc.format (which is intended for callers supplying their own
    // pixels).
    d.format = TextureFormat::RGB8;
    return createFromData(backend, pixels.data(), d);
}

void Texture::bind(int unit) const {
    if (m_backend && m_texture) m_backend->bindTexture(unit, m_texture);
}

void Texture::unbind(int unit) const {
    if (m_backend) m_backend->bindTexture(unit, 0);
}

} // namespace rendering
} // namespace be
