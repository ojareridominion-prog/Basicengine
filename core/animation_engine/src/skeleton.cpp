/* ============================================================================
 * Basicengine - animation: skeleton implementation
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers — pure C++17 + math types.
 * ========================================================================== */

#include "be/animation/skeleton.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace animation {

Skeleton::Skeleton()  = default;
Skeleton::~Skeleton() = default;

// ------------------------------------------------------------------ Build
int Skeleton::addBone(const std::string& name, int parent,
                      const BonePose& bindPose) {
    // Validate parent index (must refer to an already-added bone, or -1).
    if (parent < -1 || parent >= static_cast<int>(m_bones.size())) {
        return -1;
    }

    // Duplicate name: return existing index, do NOT modify existing data.
    // (Keeps addBone idempotent; callers update via bone(index) = ...)
    auto it = m_nameToIndex.find(name);
    if (it != m_nameToIndex.end()) {
        return it->second;
    }

    Bone b;
    b.name     = name;
    b.parent   = parent;
    b.bindPose = bindPose;

    const int idx = static_cast<int>(m_bones.size());
    m_bones.push_back(std::move(b));
    m_nameToIndex[m_bones.back().name] = idx;
    m_bindDirty = true;
    return idx;
}

int Skeleton::addBone(const Bone& bone) {
    return addBone(bone.name, bone.parent, bone.bindPose);
}

int Skeleton::findBone(const std::string& name) const {
    auto it = m_nameToIndex.find(name);
    return (it != m_nameToIndex.end()) ? it->second : -1;
}

int Skeleton::boneCount() const { return static_cast<int>(m_bones.size()); }
bool Skeleton::empty()    const { return m_bones.empty(); }

const Bone& Skeleton::bone(int index) const {
    return m_bones[static_cast<size_t>(index)];
}
Bone& Skeleton::bone(int index) {
    return m_bones[static_cast<size_t>(index)];
}
const std::string& Skeleton::boneName(int index) const {
    return m_bones[static_cast<size_t>(index)].name;
}
const std::vector<Bone>& Skeleton::bones() const { return m_bones; }

// --------------------------------------------------------------- Bind pose
void Skeleton::finalizeBindPose() const {
    const size_t n = m_bones.size();
    if (n == 0) { m_bindDirty = false; return; }

    // Compute world bind transforms parent-first. Bones with invalid parent
    // ordering fall back to root-level (defensive; user contract is
    // parent < index).
    std::vector<Mat4> bindWorld(n, Mat4::identity());
    for (size_t i = 0; i < n; ++i) {
        const Bone& b      = m_bones[i];
        const Mat4  local  = b.bindPose.toMatrix();
        if (b.parent >= 0 && static_cast<size_t>(b.parent) < i) {
            bindWorld[i] = bindWorld[static_cast<size_t>(b.parent)] * local;
        } else {
            bindWorld[i] = local;
        }
    }

    // inverseBindMatrix = inverse(worldBind)
    for (size_t i = 0; i < n; ++i) {
        m_bones[i].inverseBindMatrix = invert(bindWorld[i]);
    }
    m_bindDirty = false;
}

void Skeleton::resetBindPoses() {
    for (auto& b : m_bones) b.bindPose = BonePose{};
    m_bindDirty = true;
}

// -------------------------------------------------------------- Transforms
void Skeleton::computeBindWorldTransforms(std::vector<Mat4>& outWorld) const {
    const size_t n = m_bones.size();
    outWorld.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const Bone& b     = m_bones[i];
        const Mat4  local = b.bindPose.toMatrix();
        if (b.parent >= 0 && static_cast<size_t>(b.parent) < i) {
            outWorld[i] = outWorld[static_cast<size_t>(b.parent)] * local;
        } else {
            outWorld[i] = local;
        }
    }
}

void Skeleton::computeWorldTransforms(const std::vector<BonePose>& localPoses,
                                      std::vector<Mat4>& outWorld) const {
    const size_t n = m_bones.size();
    outWorld.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const Bone&     b    = m_bones[i];
        const BonePose& pose = (i < localPoses.size()) ? localPoses[i]
                                                        : b.bindPose;
        const Mat4 local = pose.toMatrix();
        if (b.parent >= 0 && static_cast<size_t>(b.parent) < i) {
            outWorld[i] = outWorld[static_cast<size_t>(b.parent)] * local;
        } else {
            outWorld[i] = local;
        }
    }
}

void Skeleton::computeSkinningPalette(const std::vector<BonePose>& localPoses,
                                      std::vector<Mat4>& outPalette) const {
    // Lazily fill inverseBindMatrix if user forgot to call finalizeBindPose().
    if (m_bindDirty) {
        const_cast<Skeleton*>(this)->finalizeBindPose();
    }

    std::vector<Mat4> world;
    computeWorldTransforms(localPoses, world);

    outPalette.resize(m_bones.size());
    for (size_t i = 0; i < m_bones.size(); ++i) {
        outPalette[i] = world[i] * m_bones[i].inverseBindMatrix;
    }
}

void Skeleton::clear() {
    m_bones.clear();
    m_nameToIndex.clear();
    m_bindDirty = true;
}

} // namespace animation
} // namespace be
