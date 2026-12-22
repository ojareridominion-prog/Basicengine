#ifndef BE_AUDIO_DECODER_HPP
#define BE_AUDIO_DECODER_HPP

/* ============================================================================
 * Basicengine - audio: streaming decoder interface
 * ----------------------------------------------------------------------------
 * All decoders emit interleaved float32 samples in [-1, 1] at the stream's
 * native sample rate and channel count. The interface is stream-shaped so
 * long music files can be decoded incrementally.
 *
 * Built-in support:  WAV (PCM 8/16/24/32-bit, mono/stereo)
 * Stub hooks:        OGG Vorbis, MP3, FLAC (Rule 4: optional third-party libs)
 *
 * Rule 1: no OS headers in core/. File I/O goes through <fstream> only.
 * ========================================================================== */

#include "be/audio/audio_types.hpp"
#include "platform/export.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace be {
namespace audio {

class BE_API DecoderStream {
public:
    virtual ~DecoderStream() = default;

    /* Open a file for decoding. Implementations may load eagerly or lazily. */
    virtual bool openFromFile(const char* path) = 0;

    /* Open from an in-memory encoded buffer. Buffer must remain valid until
     * close() or destructor. */
    virtual bool openFromMemory(const uint8_t* data, size_t size) = 0;

    virtual void close()      = 0;
    virtual bool isOpen() const = 0;

    /* Native format of the stream. Zero until opened. */
    virtual uint32_t sampleRate() const = 0;
    virtual uint32_t channels()   const = 0;

    /* Total frame count, or 0 if unknown (pure streaming decoders). */
    virtual uint64_t frameCount() const = 0;

    /* Read up to maxFrames frames into out. Returns number of frames actually
     * written. Returns 0 at end of stream. */
    virtual size_t read(float* out, size_t maxFrames) = 0;

    /* Seek to a specific frame. Returns false when unsupported. */
    virtual bool seek(uint64_t frame) = 0;

    virtual const char* formatName() const = 0;

    /* Diagnostic for the most recent failure. Empty when no error. */
    virtual const std::string& lastError() const {
        static const std::string kEmpty;
        return kEmpty;
    }
};

/* Factory that tries known formats in order. Returns nullptr when no decoder
 * could open the file; outError receives a human-readable reason. */
BE_API std::unique_ptr<DecoderStream> createDecoderForFile(
    const char* path, std::string* outError = nullptr);

/* Convenience constructor for the built-in WAV decoder. */
BE_API std::unique_ptr<DecoderStream> createWavDecoder();

/* Convenience: decode the entire file into an in-memory clip. Prefer the
 * streaming interface for long files. */
BE_API bool decodeFileToClip(const char* path, AudioClip& outClip,
                             std::string* outError = nullptr);

} // namespace audio
} // namespace be

#endif // BE_AUDIO_DECODER_HPP
