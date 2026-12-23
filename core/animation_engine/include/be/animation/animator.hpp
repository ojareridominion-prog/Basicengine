#ifndef BE_ANIMATION_ANIMATOR_HPP
#define BE_ANIMATION_ANIMATOR_HPP

/* ============================================================================
 * Basicengine - animation: playback + crossfade + skinning palette
 * ----------------------------------------------------------------------------
 * Owns:
 *   - playback clock (speed-scaled)
 *   - primary clip + time
 *   - optional secondary clip + blend weight (for crossfades)
 *   - cached pose arrays + world transforms + skinning palette
 *
 * Typical per-frame flow:
 *     animator.update(dt);
 *     std::vector<math::Mat4> palette;
 *     animator.computeSkinningPalette(palette);
 *     renderer.uploadPalette(palette);
 *
 * Or, if you want to inspect the pose without skinning:
 *     animator.update(dt);
 *     const std::vector<BonePose>& pose = animator.evaluate();
 *
 * Notes:
 *   - If no clip has been played, evaluate() returns the skeleton's bind pose.
 *   - crossfadeTo() requires an active clip; if none, it acts like play().
 *   - Blend weight advances in scaled time (same clock as clip time), so
 *     setting speed=0 freezes both clip time and blend progress.
 * ========================================================================== */

#include "be/animation/animator.hpp"
#include "be/animation/clip.hpp"
#include "be/animation/skeleton.hpp"
#include "platform/export.h"

#include <vector>

namespace be {
namespace animation {

class BE_API Animator {
public:
    Animator();
    explicit Animator(const Skeleton* skeleton);
    ~Animator();

    Animator(const Animator&) = delete;
    Animator& operator=(const Animator&) = delete;

    // ----------------------------------------------------------- Skeleton
    void            setSkeleton(const Skeleton* skeleton);
    const Skeleton* skeleton() const;

    // --------------------------------------------------------- Playback
    // Play a clip immediately (no blend). Cancels any active crossfade.
    void play(const AnimationClip* clip, float startTime = 0.0f);

    // Begin crossfading to `clip` over blendDuration seconds. The previous
    // clip (if any) is kept and blended out. If no clip is currently playing
    // or blendDuration <= 0, behaves like play().
    void crossfadeTo(const AnimationClip* clip, float blendDuration,
                     float startTime = 0.0f);

    void pause();
    void resume();
    void stop();

    bool isPlaying()    const;
    bool isPaused()     const;
    bool isCrossfading() const;

    void  setSpeed(float speed);
    float speed() const;

    // Current playhead of the primary clip (seconds, before wrap).
    void  setTime(float time);
    float time() const;

    // Advance clocks by dt (in *scaled* time = dt * speed).
    void update(float dt);

    // ----------------------------------------------- Pose / skinning
    // Evaluate the current blended pose. Returns a vector with one entry per
    // skeleton bone. Unanimated channels fall back to the bone's bind pose.
    const std::vector<BonePose>& evaluate();

    // Final skinning palette: for each bone, world * inverseBindMatrix.
    // outPalette is resized to skeleton bone count. Internally calls
    // evaluate().
    void computeSkinningPalette(std::vector<Mat4>& outPalette);

private:
    void rebuildPoseArrays();
    void resetPoseArraysToBind();

    const Skeleton*      m_skeleton = nullptr;

    const AnimationClip* m_primary       = nullptr;
    float                m_primaryTime   = 0.0f;

    const AnimationClip* m_secondary     = nullptr;
    float                m_secondaryTime = 0.0f;
    float                m_blendDuration = 0.0f;
    float                m_blendElapsed  = 0.0f;

    float m_speed   = 1.0f;
    bool  m_playing = false;
    bool  m_paused  = false;

    std::vector<BonePose> m_posePrimary;
    std::vector<BonePose> m_poseSecondary;
    std::vector<BonePose> m_poseFinal;
    std::vector<Mat4>     m_worldTransforms;
};

} // namespace animation
} // namespace be

#endif // BE_ANIMATION_ANIMATOR_HPP
