/* ============================================================================
 * Basicengine - animation: playback + crossfade + skinning palette
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers — pure C++17 + math types.
 * ========================================================================== */

#include "be/animation/animator.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace animation {

namespace {

// Blend poses a -> b by weight w in [0,1]. w=0 -> a, w=1 -> b.
inline void blendPose(const BonePose& a, const BonePose& b, float w,
                      BonePose& out) {
    out.translation = a.translation + (b.translation - a.translation) * w;
    out.rotation    = math::slerp(a.rotation, b.rotation, w);
    out.scale       = a.scale + (b.scale - a.scale) * w;
}

} // namespace

Animator::Animator() = default;

Animator::Animator(const Skeleton* skeleton) : m_skeleton(skeleton) {
    rebuildPoseArrays();
}

Animator::~Animator() = default;

// ----------------------------------------------------------- Skeleton
void Animator::setSkeleton(const Skeleton* skeleton) {
    m_skeleton = skeleton;
    rebuildPoseArrays();
}

const Skeleton* Animator::skeleton() const { return m_skeleton; }

void Animator::rebuildPoseArrays() {
    if (!m_skeleton) {
        m_posePrimary.clear();
        m_poseSecondary.clear();
        m_poseFinal.clear();
        m_worldTransforms.clear();
        return;
    }

    const size_t n = static_cast<size_t>(m_skeleton->boneCount());
    m_posePrimary.assign(n, BonePose{});
    m_poseSecondary.assign(n, BonePose{});
    m_poseFinal.assign(n, BonePose{});

    for (size_t i = 0; i < n; ++i) {
        const BonePose& bp = m_skeleton->bone(static_cast<int>(i)).bindPose;
        m_posePrimary[i]   = bp;
        m_poseSecondary[i] = bp;
        m_poseFinal[i]     = bp;
    }
}

void Animator::resetPoseArraysToBind() {
    if (!m_skeleton) return;
    const size_t n = static_cast<size_t>(m_skeleton->boneCount());
    for (size_t i = 0; i < n; ++i) {
        const BonePose& bp = m_skeleton->bone(static_cast<int>(i)).bindPose;
        m_posePrimary[i]   = bp;
        m_poseSecondary[i] = bp;
    }
}

// --------------------------------------------------------- Playback
void Animator::play(const AnimationClip* clip, float startTime) {
    m_primary       = clip;
    m_primaryTime   = startTime;

    m_secondary     = nullptr;
    m_secondaryTime = 0.0f;
    m_blendDuration = 0.0f;
    m_blendElapsed  = 0.0f;

    m_playing = (clip != nullptr);
    m_paused  = false;
}

void Animator::crossfadeTo(const AnimationClip* clip, float blendDuration,
                           float startTime) {
    if (!clip) { play(nullptr); return; }

    // No active clip or instant switch -> just play.
    if (!m_primary || blendDuration <= 0.0f) {
        play(clip, startTime);
        return;
    }

    m_secondary     = m_primary;
    m_secondaryTime = m_primaryTime;

    m_primary       = clip;
    m_primaryTime   = startTime;

    m_blendDuration = blendDuration;
    m_blendElapsed  = 0.0f;

    m_playing = true;
    m_paused  = false;
}

void Animator::pause()  { m_paused = true;  }
void Animator::resume() { m_paused = false; }

void Animator::stop() {
    m_playing       = false;
    m_paused        = false;
    m_primary       = nullptr;
    m_secondary     = nullptr;
    m_primaryTime   = 0.0f;
    m_secondaryTime = 0.0f;
    m_blendDuration = 0.0f;
    m_blendElapsed  = 0.0f;
    resetPoseArraysToBind();
    if (m_skeleton) {
        const size_t n = static_cast<size_t>(m_skeleton->boneCount());
        m_poseFinal.resize(n);
        for (size_t i = 0; i < n; ++i) {
            m_poseFinal[i] = m_skeleton->bone(static_cast<int>(i)).bindPose;
        }
    }
}

bool Animator::isPlaying()    const { return m_playing; }
bool Animator::isPaused()     const { return m_paused;  }
bool Animator::isCrossfading() const { return m_secondary != nullptr; }

void  Animator::setSpeed(float speed) { m_speed = speed; }
float Animator::speed() const { return m_speed; }

void  Animator::setTime(float time) { m_primaryTime = time; }
float Animator::time() const { return m_primaryTime; }

void Animator::update(float dt) {
    if (!m_playing || m_paused) return;

    const float scaledDt = dt * m_speed;

    if (m_primary)   m_primaryTime   += scaledDt;
    if (m_secondary) {
        m_secondaryTime += scaledDt;
        m_blendElapsed  += scaledDt;
    }

    // Complete crossfade when elapsed >= duration (or duration == 0).
    if (m_secondary &&
        (m_blendDuration <= 0.0f || m_blendElapsed >= m_blendDuration)) {
        m_secondary     = nullptr;
        m_secondaryTime = 0.0f;
        m_blendDuration = 0.0f;
        m_blendElapsed  = 0.0f;
    }
}

// ----------------------------------------------- Pose / skinning
const std::vector<BonePose>& Animator::evaluate() {
    if (!m_skeleton) {
        m_poseFinal.clear();
        return m_poseFinal;
    }

    const size_t n = static_cast<size_t>(m_skeleton->boneCount());
    if (m_poseFinal.size() != n)      m_poseFinal.resize(n);
    if (m_posePrimary.size() != n)    m_posePrimary.resize(n);
    if (m_poseSecondary.size() != n)  m_poseSecondary.resize(n);

    // Start from bind pose (unanimated channels retain this value).
    for (size_t i = 0; i < n; ++i) {
        m_poseFinal[i] = m_skeleton->bone(static_cast<int>(i)).bindPose;
    }

    if (!m_primary) {
        return m_poseFinal;
    }

    // Sample primary clip.
    for (size_t i = 0; i < n; ++i) {
        m_posePrimary[i] = m_skeleton->bone(static_cast<int>(i)).bindPose;
    }
    m_primary->sample(m_primaryTime, m_posePrimary, static_cast<int>(n));

    if (!m_secondary) {
        // No blend in progress — final pose is the primary clip's pose.
        m_poseFinal = m_posePrimary;
        return m_poseFinal;
    }

    // Sample secondary clip.
    for (size_t i = 0; i < n; ++i) {
        m_poseSecondary[i] = m_skeleton->bone(static_cast<int>(i)).bindPose;
    }
    m_secondary->sample(m_secondaryTime, m_poseSecondary, static_cast<int>(n));

    // Compute blend weight.
    float w = 1.0f;
    if (m_blendDuration > 0.0f) {
        w = m_blendElapsed / m_blendDuration;
        if (w < 0.0f) w = 0.0f;
        if (w > 1.0f) w = 1.0f;
    }

    // w=0 -> secondary (old), w=1 -> primary (new).
    for (size_t i = 0; i < n; ++i) {
        blendPose(m_poseSecondary[i], m_posePrimary[i], w, m_poseFinal[i]);
    }
    return m_poseFinal;
}

void Animator::computeSkinningPalette(std::vector<Mat4>& outPalette) {
    if (!m_skeleton) {
        outPalette.clear();
        return;
    }
    const std::vector<BonePose>& pose = evaluate();
    m_skeleton->computeSkinningPalette(pose, outPalette);
}

} // namespace animation
} // namespace be
