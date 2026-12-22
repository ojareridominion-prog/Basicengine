#ifndef BE_PHYSICS_BROADPHASE_HPP
#define BE_PHYSICS_BROADPHASE_HPP

/* ============================================================================
 * Basicengine - physics: broadphase
 * ----------------------------------------------------------------------------
 * Sweep-and-prune over AABBs sorted along the X axis. Deterministic given
 * insertion order: std::sort is deterministic and the sweep visits pairs in
 * lexicographic (a, b) index order.
 * ========================================================================== */

#include "be/physics/physics_types.hpp"

#include <cstdint>
#include <vector>

namespace be {
namespace physics {

struct BroadphasePair {
    uint32_t a = 0;
    uint32_t b = 0;  // always a < b
};

class BE_API BroadphaseSweep {
public:
    BroadphaseSweep();

    /* Drop all entries; call at the start of each step. */
    void clear();

    /* Register an AABB under a caller-defined index. */
    void insert(uint32_t index, const AABB& box);

    /* Compute candidate overlapping pairs. Pairs are sorted by (a, b) with
     * a < b, no duplicates. */
    void computePairs(std::vector<BroadphasePair>& outPairs);

    size_t size() const { return m_entries.size(); }

private:
    struct Entry {
        AABB     box;
        uint32_t index;
    };

    std::vector<Entry>          m_entries;
    std::vector<BroadphasePair> m_tempPairs;
    std::vector<Entry*>         m_sorted;  // pointing into m_entries (reused)
};

} // namespace physics
} // namespace be

#endif // BE_PHYSICS_BROADPHASE_HPP
