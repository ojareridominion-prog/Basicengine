/* ============================================================================
 * Basicengine - animation: keyframe clip implementation
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers — pure C++17 + math types.
 * ========================================================================== */

#include "be/animation/clip.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace animation {

namespace {

inline float lerpTime(float t, float t0, float t1) {
    if (t1 <= t0) return 0.0f;
    const float u = (t - t0) / (t1 - t0);
    return (u < 0.0f) ? 0.0f : (u > 1.0f ? 1.0f : u);
}

inline float smoothStep(float u) {
    return u * u * (3.0f - 2.0f * u);
}

// Find the bracketing indices around `t` in a sorted key list.
// Precondition: keys.size() >= 2, keys.front().time <= t <= keys.back().time.
template <typename KeyT>
inline void findBracket(const std::vector<KeyT>& keys, float t,
                        size_t& lo, size_t& hi) {
    lo = 0;
    hi = keys.size() - 1;
    while (lo + 1 < hi) {
        const size_t mid = (lo + hi) >> 1;
        if (keys[mid].time <= t) lo = mid;
        else                     hi = mid;
    }
}

Vec3 evaluateVec3Keys(const std::vector<TranslationKey>& keys, float t,
                      Interpolation interp, bool& outHas) {
    outHas = false;
    if (keys.empty()) return Vec3{};
    outHas = true;

    if (t <= keys.front().time) return keys.front().value;
    if (t >= keys.back().time)  return keys.back().value;

    size_t lo = 0, hi = 0;
    findBracket(keys, t, lo, hi);
    const auto& k0 = keys[lo];
    const auto& k1 = keys[hi];

    if (interp == Interpolation::Step) return k0.value;
    float u = lerpTime(t, k0.time, k1.time);
    if (interp == Interpolation::Smooth) u = smoothStep(u);
    return k0.value + (k1.value - k0.value) * u;
}

Vec3 evaluateScaleKeys(const std::vector<ScaleKey>& keys, float t,
                       Interpolation interp, bool& outHas) {
    outHas = false;
    if (keys.empty()) return Vec3{};
    outHas = true;

    if (t <= keys.front().time) return keys.front().value;
    if (t >= keys.back().time)  return keys.back().value;

    size_t lo = 0, hi = 0;
    findBracket(keys, t, lo, hi);
    const auto& k0 = keys[lo];
    const auto& k1 = keys[hi];

    if (interp == Interpolation::Step) return k0.value;
    float u = lerpTime(t, k0.time, k1.time);
    if (interp == Interpolation::Smooth) u = smoothStep(u);
    return k0.value + (k1.value - k0.value) * u;
}

Quat evaluateQuatKeys(const std::vector<RotationKey>& keys, float t,
                      Interpolation interp, bool& outHas) {
    outHas = false;
    if (keys.empty()) return Quat::identity();
    outHas = true;

    if (t <= keys.front().time) return keys.front().value;
    if (t >= keys.back().time)  return keys.back().value;

    size_t lo = 0, hi = 0;
    findBracket(keys, t, lo, hi);
    const auto& k0 = keys[lo];
    const auto& k1 = keys[hi];

    if (interp == Interpolation::Step) return k0.value;
    float u = lerpTime(t, k0.time, k1.time);
    if (interp == Interpolation::Smooth) u = smoothStep(u);
    return math::slerp(k0.value, k1.value, u);
}

} // namespace

// ----------------------------------------------------------------------------
// TransformTrack
// ----------------------------------------------------------------------------
void TransformTrack::addTranslation(float time, const Vec3& value) {
    translations.push_back({ time, value });
}
void TransformTrack::addRotation(float time, const Quat& value) {
    rotations.push_back({ time, value });
}
void TransformTrack::addScale(float time, const Vec3& value) {
    scales.push_back({ time, value });
}

void TransformTrack::sortKeys() {
    std::sort(translations.begin(), translations.end(),
              [](const TranslationKey& a, const TranslationKey& b) {
                  return a.time < b.time;
              });
    std::sort(rotations.begin(), rotations.end(),
              [](const RotationKey& a, const RotationKey& b) {
                  return a.time < b.time;
              });
    std::sort(scales.begin(), scales.end(),
              [](const ScaleKey& a, const ScaleKey& b) {
                  return a.time < b.time;
              });
}

float TransformTrack::maxTime() const {
    float m = 0.0f;
    if (!translations.empty()) m = std::max(m, translations.back().time);
    if (!rotations.empty())    m = std::max(m, rotations.back().time);
    if (!scales.empty())       m = std::max(m, scales.back().time);
    return m;
}

void TransformTrack::sample(float time,
                            Vec3& outTranslation, bool& outHasTranslation,
                            Quat& outRotation,    bool& outHasRotation,
                            Vec3& outScale,       bool& outHasScale) const {
    outHasTranslation = false;
    outHasRotation    = false;
    outHasScale       = false;

    if (!translations.empty()) {
        outTranslation = evaluateVec3Keys(translations, time, interpolation,
                                          outHasTranslation);
    }
    if (!rotations.empty()) {
        outRotation = evaluateQuatKeys(rotations, time, interpolation,
                                       outHasRotation);
    }
    if (!scales.empty()) {
        outScale = evaluateScaleKeys(scales, time, interpolation, outHasScale);
    }
}

// ----------------------------------------------------------------------------
// AnimationClip
// ----------------------------------------------------------------------------
AnimationClip::AnimationClip()  = default;
AnimationClip::~AnimationClip() = default;

void AnimationClip::setName(const std::string& name) { m_name = name; }
const std::string& AnimationClip::name() const { return m_name; }

void AnimationClip::setDuration(float duration) {
    m_duration     = duration;
    m_autoDuration = false;
}
float AnimationClip::duration() const { return m_duration; }

void AnimationClip::setAutoDuration(bool enabled) {
    m_autoDuration = enabled;
    if (enabled) {
        float m = 0.0f;
        for (const auto& bt : m_tracks) {
            m = std::max(m, bt.transform.maxTime());
        }
        m_duration = m;
    }
}
bool AnimationClip::autoDuration() const { return m_autoDuration; }

void AnimationClip::setWrapMode(WrapMode mode) { m_wrapMode = mode; }
WrapMode AnimationClip::wrapMode() const { return m_wrapMode; }

void AnimationClip::setBoneTrack(int boneIndex, const TransformTrack& trackIn) {
    // Copy + sort so that sample() can always assume sorted keys.
    TransformTrack track = trackIn;
    track.sortKeys();

    for (auto& bt : m_tracks) {
        if (bt.boneIndex == boneIndex) {
            bt.transform = std::move(track);
            if (m_autoDuration) setAutoDuration(true);
            return;
        }
    }
    m_tracks.push_back({ boneIndex, std::move(track) });
    if (m_autoDuration) setAutoDuration(true);
}

void AnimationClip::removeBoneTrack(int boneIndex) {
    m_tracks.erase(
        std::remove_if(m_tracks.begin(), m_tracks.end(),
                       [boneIndex](const BoneTrack& bt) {
                           return bt.boneIndex == boneIndex;
                       }),
        m_tracks.end());
    if (m_autoDuration) setAutoDuration(true);
}

const TransformTrack* AnimationClip::findBoneTrack(int boneIndex) const {
    for (const auto& bt : m_tracks) {
        if (bt.boneIndex == boneIndex) return &bt.transform;
    }
    return nullptr;
}

size_t AnimationClip::boneTrackCount() const { return m_tracks.size(); }
const BoneTrack& AnimationClip::boneTrack(size_t i) const {
    return m_tracks[i];
}

void AnimationClip::finalize() {
    for (auto& bt : m_tracks) bt.transform.sortKeys();
    if (m_autoDuration) setAutoDuration(true);
}

void AnimationClip::clear() {
    m_tracks.clear();
    m_duration = 0.0f;
}

float AnimationClip::normalizeTime(float time) const {
    if (m_duration <= 0.0f) return 0.0f;

    switch (m_wrapMode) {
        case WrapMode::Clamp:
            if (time < 0.0f)       return 0.0f;
            if (time > m_duration) return m_duration;
            return time;

        case WrapMode::Loop: {
            float t = std::fmod(time, m_duration);
            if (t < 0.0f) t += m_duration;
            return t;
        }

        case WrapMode::PingPong: {
            const float period = m_duration * 2.0f;
            float t = std::fmod(time, period);
            if (t < 0.0f) t += period;
            if (t > m_duration) t = period - t;
            return t;
        }
    }
    return time;  // unreachable
}

void AnimationClip::sample(float time,
                           std::vector<BonePose>& inOutPoses,
                           int boneCount) const {
    const float t = normalizeTime(time);
    const int   n = std::min(boneCount, static_cast<int>(inOutPoses.size()));

    for (const auto& bt : m_tracks) {
        if (bt.boneIndex < 0 || bt.boneIndex >= n) continue;

        BonePose& pose = inOutPoses[static_cast<size_t>(bt.boneIndex)];
        Vec3  tr{};  bool hasT = false;
        Quat  rot{}; bool hasR = false;
        Vec3  sc{};  bool hasS = false;

        bt.transform.sample(t, tr, hasT, rot, hasR, sc, hasS);

        if (hasT) pose.translation = tr;
        if (hasR) pose.rotation    = rot;
        if (hasS) pose.scale       = sc;
    }
}

void AnimationClip::sampleWithRestPose(float time,
                                       const std::vector<BonePose>& restPose,
                                       std::vector<BonePose>& outPoses) const {
    outPoses = restPose;
    sample(time, outPoses, static_cast<int>(outPoses.size()));
}

} // namespace animation
} // namespace be
