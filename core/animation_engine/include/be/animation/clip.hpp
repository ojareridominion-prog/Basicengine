#ifndef BE_ANIMATION_CLIP_HPP
#define BE_ANIMATION_CLIP_HPP

/* ============================================================================
 * Basicengine - animation: keyframe clip
 * ----------------------------------------------------------------------------
 * A clip holds one TransformTrack per animated bone. Each track has independent
 * translation / rotation / scale keyframe lists (any of which may be empty —
 * an empty list means "this bone is not animated on this channel").
 *
 * Track evaluation:
 *   - Keys are assumed sorted by time (sortKeys() is called automatically by
 *     setBoneTrack; call finalize() if you mutate a track after adding it).
 *   - Interpolation follows TransformTrack::interpolation (Step/Linear/Smooth).
 *   - Rotation uses slerp (with shortest-path correction).
 *
 * Clip evaluation:
 *   - sample() writes ONLY the channels that have keyframes, leaving other
 *     channels of inOutPoses untouched. Pre-fill with bind poses to get
 *     "rest pose for unanimated channels".
 *   - Time is normalized via wrapMode() before sampling (Clamp / Loop /
 *     PingPong). Duration <= 0 is treated as 0.
 * ========================================================================== */

#include "be/animation/types.hpp"
#include "platform/export.h"

#include <string>
#include <vector>

namespace be {
namespace animation {

// ----------------------------------------------------------------------------
// Keyframe types
// ----------------------------------------------------------------------------
struct TranslationKey { float time = 0.0f; Vec3 value{ 0, 0, 0 }; };
struct RotationKey    { float time = 0.0f; Quat value{ 0, 0, 0, 1 }; };
struct ScaleKey       { float time = 0.0f; Vec3 value{ 1, 1, 1 }; };

// ----------------------------------------------------------------------------
// TransformTrack: one bone's channels.
// ----------------------------------------------------------------------------
struct TransformTrack {
    std::vector<TranslationKey> translations;
    std::vector<RotationKey>    rotations;
    std::vector<ScaleKey>       scales;
    Interpolation               interpolation = Interpolation::Linear;

    bool empty() const {
        return translations.empty() && rotations.empty() && scales.empty();
    }

    // Append keys. Order doesn't matter — sortKeys() will be called by
    // setBoneTrack()/finalize(), or you may call it explicitly.
    void addTranslation(float time, const Vec3& value);
    void addRotation   (float time, const Quat& value);
    void addScale      (float time, const Vec3& value);

    // Sort all key lists by ascending time. Idempotent.
    void sortKeys();

    // Largest keyframe time in this track (0 if empty).
    float maxTime() const;

    // Sample the track at `time`. For each channel:
    //   outHasX = true  -> outX contains the sampled value
    //   outHasX = false -> channel has no keyframes; outX is untouched
    void sample(float time,
                Vec3& outTranslation, bool& outHasTranslation,
                Quat& outRotation,    bool& outHasRotation,
                Vec3& outScale,       bool& outHasScale) const;
};

// ----------------------------------------------------------------------------
// BoneTrack: binding of a track to a specific bone index.
// ----------------------------------------------------------------------------
struct BoneTrack {
    int            boneIndex = -1;
    TransformTrack transform;
};

// ----------------------------------------------------------------------------
// AnimationClip
// ----------------------------------------------------------------------------
class BE_API AnimationClip {
public:
    AnimationClip();
    ~AnimationClip();

    AnimationClip(const AnimationClip&) = default;
    AnimationClip& operator=(const AnimationClip&) = default;

    void               setName(const std::string& name);
    const std::string& name() const;

    // Duration in seconds. When autoDuration is true (default) the duration
    // is derived from max keyframe time across all tracks. Call
    // setDuration() to pin an explicit value; setAutoDuration(true) resumes
    // auto-tracking.
    void  setDuration(float duration);
    float duration() const;
    void  setAutoDuration(bool enabled);
    bool  autoDuration() const;

    void     setWrapMode(WrapMode mode);
    WrapMode wrapMode() const;

    // Add or replace the track for a bone. Sorts the track's keyframes.
    void setBoneTrack(int boneIndex, const TransformTrack& track);
    void removeBoneTrack(int boneIndex);
    const TransformTrack* findBoneTrack(int boneIndex) const;

    size_t           boneTrackCount() const;
    const BoneTrack& boneTrack(size_t i) const;

    // Re-sort all tracks and (if autoDuration) refresh duration. Call after
    // mutating a track obtained via a non-const path or boneTrack().
    void finalize();

    void clear();

    // Map `time` through wrapMode() and duration(). Used internally by
    // sample(); exposed for callers that want to compute "playhead" times.
    float normalizeTime(float time) const;

    // Sample the clip into inOutPoses. inOutPoses must have at least
    // boneCount entries. Channels without keyframes are left untouched.
    void sample(float time,
                std::vector<BonePose>& inOutPoses,
                int boneCount) const;

    // Convenience: pre-fill outPoses with restPose, then sample.
    void sampleWithRestPose(float time,
                            const std::vector<BonePose>& restPose,
                            std::vector<BonePose>& outPoses) const;

private:
    std::string             m_name;
    float                   m_duration     = 0.0f;
    bool                    m_autoDuration = true;
    WrapMode                m_wrapMode     = WrapMode::Loop;
    std::vector<BoneTrack>  m_tracks;
};

} // namespace animation
} // namespace be

#endif // BE_ANIMATION_CLIP_HPP
                                                
