#ifndef BE_AUDIO_BACKEND_HPP
#define BE_AUDIO_BACKEND_HPP

/* ============================================================================
 * Basicengine - audio: device backend interface + OS-neutral ring buffer
 * ----------------------------------------------------------------------------
 * AudioBackend abstracts the native audio API (AAudio / OpenSLES on Android,
 * CoreAudio on Apple, WASAPI on Windows, ALSA on Linux). Concrete backends
 * live in the platform layer; core provides:
 *
 *   - The abstract AudioBackend interface
 *   - A NullAudioBackend fallback (headless / no device)
 *   - AudioRingBuffer: a lock-free SPSC ring for passing samples from the
 *     mixer thread to the audio callback thread
 *   - A factory registration hook so the platform layer can install its own
 *     backend creator without the core depending on OS headers
 *
 * Rule 1: no OS headers here.
 * ========================================================================== */

#include "be/audio/audio_types.hpp"
#include "platform/export.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace be {
namespace audio {

/* Called by the backend to pull mixed samples. The implementation should
 * typically delegate to AudioMixer::mix. */
using AudioRenderCallback = void (*)(float* output, size_t frames,
                                     uint32_t channels, void* userData);

class BE_API AudioBackend {
public:
    virtual ~AudioBackend() = default;

    virtual const char* name()   const = 0;
    virtual bool        isNull() const = 0;

    /* Initialize the device. preferredSampleRate / preferredChannels /
     * preferredBufferFrames may be adjusted by the backend; query the
     * actual values via sampleRate() / channels() / bufferFrames() after
     * init succeeds. */
    virtual bool init(uint32_t preferredSampleRate,
                      uint32_t preferredChannels,
                      uint32_t preferredBufferFrames) = 0;

    virtual void shutdown()            = 0;
    virtual bool isInitialized() const = 0;

    virtual bool start()          = 0;
    virtual void stop()           = 0;
    virtual bool isRunning() const = 0;

    virtual void setRenderCallback(AudioRenderCallback cb, void* userData) = 0;

    virtual uint32_t sampleRate()   const = 0;
    virtual uint32_t channels()     const = 0;
    virtual uint32_t bufferFrames() const = 0;
};

/* Factory: returns a backend. By default the null backend is returned.
 * Platform layers may install their own factory via setAudioBackendFactory()
 * during engine startup. */
BE_API AudioBackend* createAudioBackend();

/* Platform-layer hook: register a creator. Only the most recently registered
 * factory is used. Pass nullptr to clear. */
using AudioBackendFactory = AudioBackend* (*)();
BE_API void setAudioBackendFactory(AudioBackendFactory factory);

/* ----------------------------------------------------------------------------
 * AudioRingBuffer
 * ----------------------------------------------------------------------------
 * Lock-free single-producer / single-consumer ring buffer of float samples.
 * Capacity must be a power of two. The producer is typically the mixer thread
 * (push) and the consumer is the native audio callback (pull), or vice-versa.
 *
 * Not reentrant; only one reader and one writer may operate concurrently.
 * -------------------------------------------------------------------------- */
template <size_t Capacity>
class AudioRingBuffer {
    static_assert((Capacity & (Capacity - 1)) == 0,
                  "AudioRingBuffer capacity must be a power of two");
public:
    AudioRingBuffer() : m_head(0), m_tail(0) {}

    size_t write(const float* data, size_t count) {
        const size_t head = m_head.load(std::memory_order_relaxed);
        const size_t tail = m_tail.load(std::memory_order_acquire);
        const size_t avail = Capacity - (head - tail);
        const size_t n = (count < avail) ? count : avail;
        for (size_t i = 0; i < n; ++i) {
            m_buffer[(head + i) & (Capacity - 1)] = data[i];
        }
        m_head.store(head + n, std::memory_order_release);
        return n;
    }

    size_t read(float* out, size_t count) {
        const size_t tail = m_tail.load(std::memory_order_relaxed);
        const size_t head = m_head.load(std::memory_order_acquire);
        const size_t avail = head - tail;
        const size_t n = (count < avail) ? count : avail;
        for (size_t i = 0; i < n; ++i) {
            out[i] = m_buffer[(tail + i) & (Capacity - 1)];
        }
        m_tail.store(tail + n, std::memory_order_release);
        return n;
    }

    size_t readable() const {
        return m_head.load(std::memory_order_acquire)
             - m_tail.load(std::memory_order_acquire);
    }
    size_t writable() const { return Capacity - readable(); }

    void clear() {
        m_head.store(0, std::memory_order_release);
        m_tail.store(0, std::memory_order_release);
    }

private:
    float               m_buffer[Capacity];
    std::atomic<size_t> m_head;
    std::atomic<size_t> m_tail;
};

} // namespace audio
} // namespace be

#endif // BE_AUDIO_BACKEND_HPP
