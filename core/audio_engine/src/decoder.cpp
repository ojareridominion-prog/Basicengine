/* ============================================================================
 * Basicengine - audio: WAV PCM decoder + stub hooks for OGG/MP3/FLAC
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers. File I/O uses <fstream>.
 * Rule 4: OGG / MP3 / FLAC decoders are stubs until an external codec is
 *         linked. Their open() methods report a clear error and return false.
 * ========================================================================== */

#include "be/audio/decoder.hpp"

#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace be {
namespace audio {

namespace {

// --- Little-endian readers --------------------------------------------------

uint16_t readU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0])
         | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0])
         | (static_cast<uint32_t>(p[1]) << 8)
         | (static_cast<uint32_t>(p[2]) << 16)
         | (static_cast<uint32_t>(p[3]) << 24);
}

// --- WAV P6/RIFF parser -----------------------------------------------------

bool parseWav(const uint8_t* data, size_t size,
              std::vector<float>& outSamples,
              uint32_t& outSampleRate, uint32_t& outChannels) {
    if (size < 44) return false;
    if (std::memcmp(data, "RIFF", 4) != 0) return false;
    if (std::memcmp(data + 8, "WAVE", 4) != 0) return false;

    uint16_t audioFormat   = 0;
    uint16_t numChannels   = 0;
    uint32_t sampleRate    = 0;
    uint16_t bitsPerSample = 0;

    const uint8_t* pcmData = nullptr;
    size_t         pcmSize = 0;

    size_t pos = 12;
    while (pos + 8 <= size) {
        const uint8_t* id        = data + pos;
        const uint32_t chunkSize = readU32LE(data + pos + 4);
        pos += 8;

        // Record data chunk even if truncated, and clamp its size.
        size_t recordSize = chunkSize;
        if (pos + recordSize > size) recordSize = (size > pos) ? (size - pos) : 0;
        if (std::memcmp(id, "data", 4) == 0 && recordSize > 0) {
            pcmData = data + pos;
            pcmSize = recordSize;
        }
        if (pos + chunkSize > size) break;  // now the "fmt " chunk cannot be truncated either

        if (std::memcmp(id, "fmt ", 4) == 0 && chunkSize >= 16) {
            audioFormat   = readU16LE(data + pos + 0);
            numChannels   = readU16LE(data + pos + 2);
            sampleRate    = readU32LE(data + pos + 4);
            bitsPerSample = readU16LE(data + pos + 14);
        }
        pos += chunkSize;
        if (chunkSize & 1u) ++pos;  // word alignment
    }

    if (!pcmData || audioFormat != 1) return false;  // 1 == PCM
    if (numChannels == 0) return false;
    if (bitsPerSample != 8 && bitsPerSample != 16 &&
        bitsPerSample != 24 && bitsPerSample != 32) {
        return false;
    }

    const size_t bytesPerSample = bitsPerSample / 8;
    const size_t totalSamples   = pcmSize / bytesPerSample;
    const size_t totalFrames    = totalSamples / numChannels;

    outSamples.resize(totalFrames * numChannels);

    for (size_t i = 0; i < totalSamples; ++i) {
        const uint8_t* src = pcmData + i * bytesPerSample;
        float sample = 0.0f;
        switch (bitsPerSample) {
            case 8: {
                // 8-bit WAV PCM is unsigned [0..255], midpoint 128.
                sample = static_cast<float>(static_cast<int>(src[0]) - 128) / 128.0f;
                break;
            }
            case 16: {
                const int16_t v = static_cast<int16_t>(readU16LE(src));
                sample = static_cast<float>(v) / 32768.0f;
                break;
            }
            case 24: {
                int32_t v = static_cast<int32_t>(
                    static_cast<uint32_t>(src[0])
                    | (static_cast<uint32_t>(src[1]) << 8)
                    | (static_cast<uint32_t>(src[2]) << 16));
                if (v & 0x800000) v |= static_cast<int32_t>(0xFF000000u);
                sample = static_cast<float>(v) / 8388608.0f;
                break;
            }
            case 32: {
                const int32_t v = static_cast<int32_t>(readU32LE(src));
                sample = static_cast<float>(v) / 2147483648.0f;
                break;
            }
        }
        outSamples[i] = sample;
    }

    outSampleRate = sampleRate;
    outChannels   = numChannels;
    return true;
}

// --- WAV decoder ------------------------------------------------------------

class WavDecoder final : public DecoderStream {
public:
    bool openFromFile(const char* path) override {
        close();
        if (!path) { m_error = "null path"; return false; }

        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) { m_error = "cannot open file"; return false; }
        const auto sz = f.tellg();
        if (sz <= 0) { m_error = "empty file"; return false; }
        f.seekg(0);

        m_fileData.resize(static_cast<size_t>(sz));
        f.read(reinterpret_cast<char*>(m_fileData.data()), sz);
        if (!f) { m_error = "read error"; m_fileData.clear(); return false; }

        return openFromMemory(m_fileData.data(), m_fileData.size());
    }

    bool openFromMemory(const uint8_t* data, size_t size) override {
        close();
        if (!data || size < 44) { m_error = "invalid data"; return false; }

        if (!parseWav(data, size, m_samples, m_sampleRate, m_channels)) {
            m_error = "not a valid PCM WAV file";
            m_samples.clear();
            return false;
        }
        m_readPos = 0;
        m_open    = true;
        m_error.clear();
        return true;
    }

    void close() override {
        m_samples.clear();
        m_fileData.clear();
        m_readPos    = 0;
        m_sampleRate = 0;
        m_channels   = 0;
        m_open       = false;
    }

    bool     isOpen()     const override { return m_open; }
    uint32_t sampleRate() const override { return m_sampleRate; }
    uint32_t channels()   const override { return m_channels; }
    uint64_t frameCount() const override {
        return m_channels ? m_samples.size() / m_channels : 0;
    }
    const char* formatName() const override { return "wav-pcm"; }

    size_t read(float* out, size_t maxFrames) override {
        if (!m_open || !out || maxFrames == 0) return 0;
        const uint64_t total = frameCount();
        if (m_readPos >= total) return 0;

        const uint64_t avail = total - m_readPos;
        const size_t   n = static_cast<size_t>(avail < maxFrames ? avail : maxFrames);

        std::memcpy(out,
                    m_samples.data() + m_readPos * m_channels,
                    n * m_channels * sizeof(float));
        m_readPos += n;
        return n;
    }

    bool seek(uint64_t frame) override {
        if (!m_open) return false;
        if (frame > frameCount()) return false;
        m_readPos = frame;
        return true;
    }

    const std::string& lastError() const override { return m_error; }

private:
    std::vector<float>   m_samples;
    std::vector<uint8_t> m_fileData;
    uint32_t             m_sampleRate = 0;
    uint32_t             m_channels   = 0;
    uint64_t             m_readPos    = 0;
    bool                 m_open       = false;
    std::string          m_error;
};

// --- Stub decoders (Rule 4) -------------------------------------------------

class StubDecoderBase : public DecoderStream {
public:
    explicit StubDecoderBase(const char* name, const char* hint)
        : m_name(name), m_hint(hint) {}

    bool openFromFile(const char* path) override {
        m_error = std::string(m_name) + " decoder not linked. " + m_hint;
        if (path) m_error += std::string(" (file: ") + path + ")";
        return false;
    }
    bool openFromMemory(const uint8_t*, size_t) override {
        m_error = std::string(m_name) + " decoder not linked. " + m_hint;
        return false;
    }
    void     close()              override {}
    bool     isOpen()        const override { return false; }
    uint32_t sampleRate()    const override { return 0; }
    uint32_t channels()      const override { return 0; }
    uint64_t frameCount()    const override { return 0; }
    size_t   read(float*, size_t) override { return 0; }
    bool     seek(uint64_t)  override { return false; }

    const char* formatName() const override { return m_name; }
    const std::string& lastError() const override { return m_error; }

protected:
    const char* m_name;
    const char* m_hint;
    std::string m_error;
};

class OggDecoder final : public StubDecoderBase {
public:
    OggDecoder()
        : StubDecoderBase("ogg-vorbis", "Link libvorbis (or stb_vorbis) to enable.") {}
};

class Mp3Decoder final : public StubDecoderBase {
public:
    Mp3Decoder()
        : StubDecoderBase("mp3", "Link libmad or minimp3 to enable.") {}
};

class FlacDecoder final : public StubDecoderBase {
public:
    FlacDecoder()
        : StubDecoderBase("flac", "Link libFLAC to enable.") {}
};

// --- Extension helper -------------------------------------------------------

bool hasExtension(const std::string& path, const char* ext) {
    const size_t elen = std::strlen(ext);
    if (path.size() < elen) return false;
    for (size_t i = 0; i < elen; ++i) {
        char a = path[path.size() - elen + i];
        char b = ext[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

} // namespace

// ============================================================================
// Public API
// ============================================================================

std::unique_ptr<DecoderStream> createWavDecoder() {
    return std::make_unique<WavDecoder>();
}

std::unique_ptr<DecoderStream> createDecoderForFile(const char* path,
                                                     std::string* outError) {
    if (!path) {
        if (outError) *outError = "null path";
        return nullptr;
    }

    // Try WAV first (most common format for short SFX).
    {
        auto wav = std::make_unique<WavDecoder>();
        if (wav->openFromFile(path)) {
            return std::unique_ptr<DecoderStream>(wav.release());
        }
    }

    // Then try format-specific stubs.
    const std::string p(path);
    if (hasExtension(p, ".ogg")) {
        auto d = std::make_unique<OggDecoder>();
        d->openFromFile(path);
        if (outError) *outError = d->lastError();
        return nullptr;
    }
    if (hasExtension(p, ".mp3")) {
        auto d = std::make_unique<Mp3Decoder>();
        d->openFromFile(path);
        if (outError) *outError = d->lastError();
        return nullptr;
    }
    if (hasExtension(p, ".flac")) {
        auto d = std::make_unique<FlacDecoder>();
        d->openFromFile(path);
        if (outError) *outError = d->lastError();
        return nullptr;
    }

    if (outError) {
        *outError = std::string("no decoder available for: ") + path +
                    " (built-in: WAV PCM only)";
    }
    return nullptr;
}

bool decodeFileToClip(const char* path, AudioClip& outClip,
                      std::string* outError) {
    WavDecoder wav;
    if (!wav.openFromFile(path)) {
        if (outError) *outError = wav.lastError();
        return false;
    }

    const uint64_t total = wav.frameCount();
    const uint32_t ch    = wav.channels();

    outClip.channels   = ch;
    outClip.sampleRate = wav.sampleRate();
    outClip.samples.resize(static_cast<size_t>(total) * ch);

    size_t read = 0;
    while (read < total) {
        const size_t n = wav.read(outClip.samples.data() + read * ch,
                                  static_cast<size_t>(total - read));
        if (n == 0) break;
        read += n;
    }
    outClip.samples.resize(read * ch);
    return true;
}

} // namespace audio
} // namespace be
