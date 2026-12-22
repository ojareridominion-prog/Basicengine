/* ============================================================================
 * Basicengine - audio: null backend + factory registration
 * ----------------------------------------------------------------------------
 * The null backend is always available and used when no platform-native
 * audio backend has been installed. Platform layers register a creator via
 * setAudioBackendFactory() during engine startup.
 *
 * Rule 1: no OS / JNI / Win32 / Cocoa / Metal / ObjC headers.
 * ========================================================================== */

#include "be/audio/backend.hpp"

#include <atomic>
#include <cstdint>

namespace be {
namespace audio {

namespace {

class NullAudioBackend final : public AudioBackend {
public:
    const char* name()   const override { return "null"; }
    bool        isNull() const override { return true; }

    bool init(uint32_t preferredSampleRate,
              uint32_t preferredChannels,
              uint32_t preferredBufferFrames) override {
        m_sampleRate   = preferredSampleRate   ? preferredSampleRate   : 44100;
        m_channels     = preferredChannels     ? preferredChannels     : 2;
        m_bufferFrames = preferredBufferFrames ? preferredBufferFrames : 512;
        m_initialized  = true;
        return true;
    }

    void shutdown() override {
        m_running     = false;
        m_initialized = false;
    }

    bool isInitialized() const override { return m_initialized; }

    bool start() override {
        if (!m_initialized) return false;
        m_running = true;
        return true;
    }

    void stop()  override { m_running = false; }
    bool isRunning() const override { return m_running; }

    void setRenderCallback(AudioRenderCallback cb, void* userData) override {
        m_cb       = cb;
        m_userData = userData;
    }

    uint32_t sampleRate()   const override { return m_sampleRate; }
    uint32_t channels()     const override { return m_channels; }
    uint32_t bufferFrames() const override { return m_bufferFrames; }

private:
    uint32_t            m_sampleRate    = 44100;
    uint32_t            m_channels      = 2;
    uint32_t            m_bufferFrames  = 512;
    bool                m_initialized   = false;
    bool                m_running       = false;
    AudioRenderCallback m_cb            = nullptr;
    void*               m_userData      = nullptr;
};

// Global factory hook (atomic so a platform layer can install it safely).
std::atomic<AudioBackendFactory> g_factory{ nullptr };

} // namespace

// ============================================================================
// Public API
// ============================================================================

AudioBackend* createAudioBackend() {
    if (AudioBackendFactory f = g_factory.load(std::memory_order_acquire)) {
        if (AudioBackend* b = f()) return b;
    }
    return new NullAudioBackend();
}

void setAudioBackendFactory(AudioBackendFactory factory) {
    g_factory.store(factory, std::memory_order_release);
}

} // namespace audio
} // namespace be
