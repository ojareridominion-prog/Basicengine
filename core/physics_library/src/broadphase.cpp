/* ============================================================================
 * Basicengine - physics: sweep-and-prune broadphase
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers. Only standard library containers and be/math/types.
 *
 * Determinism: entries are sorted by AABB.min.x using std::sort (deterministic
 * given the input order). The sweep produces pairs in a deterministic order
 * because (i) the sorted array is deterministic and (ii) each (i, j) pair with
 * i < j is visited at most once.
 * ========================================================================== */

#include "be/physics/broadphase.hpp"

#include <algorithm>

namespace be {
namespace physics {

BroadphaseSweep::BroadphaseSweep() = default;

void BroadphaseSweep::clear() {
    m_entries.clear();
    m_sorted.clear();
}

void BroadphaseSweep::insert(uint32_t index, const AABB& box) {
    m_entries.push_back(Entry{ box, index });
}

void BroadphaseSweep::computePairs(std::vector<BroadphasePair>& outPairs) {
    outPairs.clear();

    const size_t n = m_entries.size();
    if (n < 2) return;

    m_sorted.clear();
    m_sorted.reserve(n);
    for (Entry& e : m_entries) m_sorted.push_back(&e);

    std::sort(m_sorted.begin(), m_sorted.end(),
              [](const Entry* a, const Entry* b) {
                  if (a->box.min.x != b->box.min.x)
                      return a->box.min.x < b->box.min.x;
                  return a->index < b->index;   // tie-break for determinism
              });

    m_tempPairs.clear();

    for (size_t i = 0; i < n; ++i) {
        const Entry& a = *m_sorted[i];
        const float maxX = a.box.max.x;

        for (size_t j = i + 1; j < n; ++j) {
            const Entry& b = *m_sorted[j];

            // Sweep-and-prune early-out on the sorted axis.
            if (b.box.min.x > maxX) break;

            // Full AABB overlap test on the remaining axes.
            if (!a.box.overlaps(b.box)) continue;

            // Canonical pair ordering (a < b).
            uint32_t lo = a.index;
            uint32_t hi = b.index;
            if (lo > hi) std::swap(lo, hi);

            m_tempPairs.push_back(BroadphasePair{ lo, hi });
        }
    }

    // Sort + deduplicate. Because entries are sorted by min.x, each pair is
    // produced at most once by the sweep; the sort below gives a canonical
    // order independent of insertion order.
    std::sort(m_tempPairs.begin(), m_tempPairs.end(),
              [](const BroadphasePair& a, const BroadphasePair& b) {
                  if (a.a != b.a) return a.a < b.a;
                  return a.b < b.b;
              });
    m_tempPairs.erase(
        std::unique(m_tempPairs.begin(), m_tempPairs.end(),
                    [](const BroadphasePair& a, const BroadphasePair& b) {
                        return a.a == b.a && a.b == b.b;
                    }),
        m_tempPairs.end());

    outPairs.swap(m_tempPairs);
}

} // namespace physics
} // namespace be
