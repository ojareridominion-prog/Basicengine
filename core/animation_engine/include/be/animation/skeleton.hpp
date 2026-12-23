#ifndef BE_ANIMATION_SKELETON_HPP
#define BE_ANIMATION_SKELETON_HPP

/* ============================================================================
 * Basicengine - animation: skeleton
 * ----------------------------------------------------------------------------
 * Holds the bone hierarchy, bind poses, and cached inverse bind matrices.
 * Bone lookup supports both index and (case-sensitive) name.
 *
 * Usage:
 *     Skeleton skel;
 *     int root = skel.addBone("Root", -1, BonePose{});
 *     int hip  = skel.addBone("Hip",  root, BonePose{ ... });
 *     int knee = skel.addBone("Knee", hip,  BonePose{ ... });
 *     skel.finalizeBindPose();                // fills inverseBindMatrix
 *
 *     // At runtime, given a local pose (one BonePose per bone):
 *     std::vector<Mat4> palette;
 *     skel.computeSkinningPalette(pose, palette);
 * ========================================================================== */

#include "be/animation/types.hpp"
#include "platform/export.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace be {
namespace animation {

class BE_API Skeleton {
public:
    Skeleton();
    ~Skeleton();

    Skeleton(const Skeleton&) = default;
    Skeleton& operator=(const Skeleton&) = default;

    // ------------------------------------------------------------------ Build
    // Add a bone. parent must be a valid index or -1 for a root. Bones must
    // be added parent-first (parent < new index). Returns the bone index,
    // or the existing index if a bone with `name` already exists (idempotent
    // no-op — existing data is preserved).
    int addBone(const std::string& name, int parent, const BonePose& bindPose);
    int addBone(const Bone& bone);

    // Lookup by name. Returns -1 when not found.
    int findBone(const std::string& name) const;

    // Accessors. Index-based accessors do NOT bounds check (caller contract).
    int                     boneCount() const;
    bool                    empty()     const;
    const Bone&             bone(int index) const;
    Bone&                   bone(int index);
    const std::string&      boneName(int index) const;
    const std::vector<Bone>& bones() const;

    // --------------------------------------------------------------- Bind pose
    // Recompute inverseBindMatrix for all bones from the current bindPose
    // fields and hierarchy. Call this after all bones are added.
    // (computeSkinningPalette() also lazily calls this when needed.)
    void finalizeBindPose() const;

    // Reset every bone's bindPose to identity (T=0, R=identity, S=1).
    void resetBindPoses();

    // -------------------------------------------------------------- Transforms
    // World-space bind transforms (computed from bindPose hierarchy).
    // outWorld is resized to boneCount().
    void computeBindWorldTransforms(std::vector<Mat4>& outWorld) const;

    // World transforms from arbitrary local poses. `localPoses` is expected to
    // have boneCount() entries; missing entries fall back to the bone's bind
    // pose. outWorld is resized to boneCount().
    void computeWorldTransforms(const std::vector<BonePose>& localPoses,
                                std::vector<Mat4>& outWorld) const;

    // Skinning palette: for each bone, world * inverseBindMatrix. This is the
    // array a renderer uploads to the GPU to skin vertices.
    void computeSkinningPalette(const std::vector<BonePose>& localPoses,
                                std::vector<Mat4>& outPalette) const;

    void clear();

private:
    std::vector<Bone>                    m_bones;
    std::unordered_map<std::string, int> m_nameToIndex;

    // Lazy auto-finalization flag: computeSkinningPalette checks this and
    // calls finalizeBindPose() on first use if it was never explicitly called.
    mutable bool m_bindDirty = true;
};

} // namespace animation
} // namespace be

#endif // BE_ANIMATION_SKELETON_HPP
