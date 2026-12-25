/* ============================================================================
 * Basicengine - physics: narrowphase collision + raycasts
 * ----------------------------------------------------------------------------
 * Rule 1: no OS headers.
 *
 * Conventions
 *   - `normal` in a ContactPoint points FROM body A TOWARD body B.
 *   - `penetration` is positive when shapes overlap.
 *   - Each manifold has up to 4 contact points. Box-Box produces up to 4 via
 *     face clipping; the other pairs produce 1.
 * ========================================================================== */

#include "be/physics/collision.hpp"

#include <algorithm>
#include <cmath>

namespace be {
namespace physics {

namespace {

// --- Small helpers -----------------------------------------------------------

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Orthonormal basis from a unit normal (deterministic axis selection).
inline void tangentBasis(const math::Vec3& n, math::Vec3& t1, math::Vec3& t2) {
    math::Vec3 ref;
    if (std::fabs(n.x) > std::fabs(n.y) && std::fabs(n.x) > std::fabs(n.z)) {
        ref = math::Vec3{ 0.0f, 1.0f, 0.0f };
    } else if (std::fabs(n.y) > std::fabs(n.z)) {
        ref = math::Vec3{ 0.0f, 0.0f, 1.0f };
    } else {
        ref = math::Vec3{ 1.0f, 0.0f, 0.0f };
    }
    t1 = math::normalize(math::cross(n, ref));
    t2 = math::cross(n, t1);
}

// Closest point on a segment to a point.
inline math::Vec3 closestPointOnSegment(const math::Vec3& p,
                                        const math::Vec3& a,
                                        const math::Vec3& b) {
    const math::Vec3 d = b - a;
    const float lenSq = math::lengthSquared(d);
    if (lenSq <= 1.0e-12f) return a;
    const float t = clampf(math::dot(p - a, d) / lenSq, 0.0f, 1.0f);
    return a + d * t;
}

// Closest points between two segments. Returns the parametric parameters.
inline void closestPointsSegments(const math::Vec3& p0A, const math::Vec3& p1A,
                                  const math::Vec3& p0B, const math::Vec3& p1B,
                                  float& sOut, float& tOut) {
    const math::Vec3 dA = p1A - p0A;
    const math::Vec3 dB = p1B - p0B;
    const math::Vec3 r  = p0A - p0B;

    const float a = math::dot(dA, dA);
    const float e = math::dot(dB, dB);
    const float f = math::dot(dB, r);

    float s = 0.0f;
    float t = 0.0f;

    if (a <= 1.0e-12f && e <= 1.0e-12f) {
        s = t = 0.0f;
    } else if (a <= 1.0e-12f) {
        t = clampf(f / e, 0.0f, 1.0f);
    } else {
        const float c = math::dot(dA, r);
        if (e <= 1.0e-12f) {
            s = clampf(-c / a, 0.0f, 1.0f);
        } else {
            const float b    = math::dot(dA, dB);
            const float denom = a * e - b * b;
            s = (denom > 1.0e-12f) ? clampf((b * f - c * e) / denom, 0.0f, 1.0f)
                                   : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = clampf(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = clampf((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    sOut = s;
    tOut = t;
}

// Box-Box SAT: returns true and fills `minAxis` (unit, from A to B) and
// `minOverlap` on overlap.
bool satBoxBox(const math::Vec3& posA, const math::Vec3& axesA[3], const math::Vec3& halfA,
               const math::Vec3& posB, const math::Vec3& axesB[3], const math::Vec3& halfB,
               math::Vec3& minAxis, float& minOverlap) {
    const math::Vec3 d = posB - posA;

    math::Vec3 testAxes[15];
    int idx = 0;
    for (int i = 0; i < 3; ++i) testAxes[idx++] = axesA[i];
    for (int i = 0; i < 3; ++i) testAxes[idx++] = axesB[i];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            const math::Vec3 c = math::cross(axesA[i], axesB[j]);
            const float len = math::length(c);
            if (len > 1.0e-6f) testAxes[idx++] = c / len;
            else testAxes[idx++] = math::Vec3{ 0.0f, 0.0f, 0.0f };
        }
    }

    minOverlap = 1.0e30f;
    minAxis    = math::Vec3{ 0.0f, 1.0f, 0.0f };

    for (int i = 0; i < 15; ++i) {
        const math::Vec3& axis = testAxes[i];
        if (math::lengthSquared(axis) < 1.0e-12f) continue;

        float rA = 0.0f, rB = 0.0f;
        for (int k = 0; k < 3; ++k) {
            rA += std::fabs(math::dot(axesA[k], axis)) * (&halfA.x)[k];
            rB += std::fabs(math::dot(axesB[k], axis)) * (&halfB.x)[k];
        }
        const float dist    = std::fabs(math::dot(d, axis));
        const float overlap = rA + rB - dist;
        if (overlap < 0.0f) return false;

        if (overlap < minOverlap) {
            minOverlap = overlap;
            minAxis    = axis;
            if (math::dot(d, axis) < 0.0f) minAxis = -minAxis;
        }
    }
    return true;
}

// Given a box's axes and half-extents, return the 4 world-space vertices of
// the face whose outward normal is closest to `refAxis` (within the box).
void boxFaceVertices(const math::Vec3& pos,
                     const math::Vec3& axes[3],
                     const math::Vec3& half,
                     int refFaceAxis,   // 0,1,2
                     float refFaceSign, // +1 or -1
                     math::Vec3 out[4]) {
    const math::Vec3 faceNormal = axes[refFaceAxis] * refFaceSign;
    const math::Vec3 faceCenter = pos + faceNormal * (&half.x)[refFaceAxis];

    int u = (refFaceAxis + 1) % 3;
    int v = (refFaceAxis + 2) % 3;

    const math::Vec3 uAxis = axes[u] * (&half.x)[u];
    const math::Vec3 vAxis = axes[v] * (&half.x)[v];

    out[0] = faceCenter + uAxis + vAxis;
    out[1] = faceCenter - uAxis + vAxis;
    out[2] = faceCenter - uAxis - vAxis;
    out[3] = faceCenter + uAxis - vAxis;
}

// Find the face of the box most anti-parallel to `refNormal`.
// Returns axis index and sign.
void findIncidentFace(const math::Vec3& refNormal,
                      const math::Vec3& axes[3],
                      int& outAxis, float& outSign) {
    float best = -1.0f;
    outAxis = 0; outSign = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = math::dot(axes[i], refNormal);
        if (std::fabs(d) > best) {
            best    = std::fabs(d);
            outAxis = i;
            outSign = (d < 0.0f) ? 1.0f : -1.0f;  // opposite to refNormal
        }
    }
}

// Clip a polygon (up to 4 vertices) against a plane; keep vertices on the
// side where dot(n, p) + d <= 0. Returns new vertex count.
int clipPolygonAgainstPlane(const math::Vec3* inVerts, int inCount,
                            const math::Vec3& planeN, float planeD,
                            math::Vec3* outVerts) {
    int outCount = 0;
    for (int i = 0; i < inCount; ++i) {
        const math::Vec3& cur  = inVerts[i];
        const math::Vec3& next = inVerts[(i + 1) % inCount];

        const float dCur  = math::dot(planeN, cur)  + planeD;
        const float dNext = math::dot(planeN, next) + planeD;

        const bool curIn  = dCur  <= 0.0f;
        const bool nextIn = dNext <= 0.0f;

        if (curIn)  outVerts[outCount++] = cur;
        if (curIn != nextIn) {
            const float denom = dCur - dNext;
            if (std::fabs(denom) > 1.0e-8f) {
                const float t = dCur / denom;
                outVerts[outCount++] = cur + (next - cur) * t;
            }
        }
    }
    return outCount;
}

} // namespace

// ============================================================================
// computeAABB
// ============================================================================
AABB computeAABB(const math::Vec3& position, const math::Quat& orientation,
                 const Shape& shape) {
    AABB out;
    switch (shape.type) {
        case ShapeType::Sphere: {
            const math::Vec3 r{ shape.radius, shape.radius, shape.radius };
            out.min = position - r;
            out.max = position + r;
            return out;
        }
        case ShapeType::Box: {
            const math::Vec3 axes[3] = {
                math::rotate(orientation, math::Vec3{ 1.0f, 0.0f, 0.0f }),
                math::rotate(orientation, math::Vec3{ 0.0f, 1.0f, 0.0f }),
                math::rotate(orientation, math::Vec3{ 0.0f, 0.0f, 1.0f })
            };
            const math::Vec3 ext{
                std::fabs(axes[0].x) * shape.halfExtents.x +
                std::fabs(axes[1].x) * shape.halfExtents.y +
                std::fabs(axes[2].x) * shape.halfExtents.z,
                std::fabs(axes[0].y) * shape.halfExtents.x +
                std::fabs(axes[1].y) * shape.halfExtents.y +
                std::fabs(axes[2].y) * shape.halfExtents.z,
                std::fabs(axes[0].z) * shape.halfExtents.x +
                std::fabs(axes[1].z) * shape.halfExtents.y +
                std::fabs(axes[2].z) * shape.halfExtents.z
            };
            out.min = position - ext;
            out.max = position + ext;
            return out;
        }
        case ShapeType::Capsule: {
            const math::Vec3 axis = math::rotate(orientation, math::Vec3{ 0.0f, 1.0f, 0.0f });
            const math::Vec3 capCenter = axis * shape.halfHeight;
            const math::Vec3 p0 = position - capCenter;
            const math::Vec3 p1 = position + capCenter;
            const math::Vec3 r{ shape.radius, shape.radius, shape.radius };
            out.min = { std::min(p0.x, p1.x) - r.x,
                        std::min(p0.y, p1.y) - r.y,
                        std::min(p0.z, p1.z) - r.z };
            out.max = { std::max(p0.x, p1.x) + r.x,
                        std::max(p0.y, p1.y) + r.y,
                        std::max(p0.z, p1.z) + r.z };
            return out;
        }
    }
    return out;
}

// ============================================================================
// Sphere-Sphere
// ============================================================================
bool collideSphereSphere(const math::Vec3& posA, float rA,
                         const math::Vec3& posB, float rB,
                         ContactManifold& out) {
    const math::Vec3 d = posB - posA;
    const float distSq = math::lengthSquared(d);
    const float rSum = rA + rB;
    if (distSq >= rSum * rSum) return false;

    const float dist = std::sqrt(distSq);
    math::Vec3 normal;
    if (dist > 1.0e-6f) normal = d / dist;
    else normal = math::Vec3{ 0.0f, 1.0f, 0.0f };

    const float penetration = rSum - dist;

    ContactPoint cp;
    cp.normal      = normal;
    cp.penetration = penetration;
    cp.position    = posA + normal * (rA - penetration * 0.5f);
    cp.rA          = cp.position - posA;
    cp.rB          = cp.position - posB;

    out.pointCount = 1;
    out.points[0]  = cp;
    return true;
}

// ============================================================================
// Sphere-Box (box can be rotated)
// ============================================================================
bool collideSphereBox(const math::Vec3& spherePos, float sphereRadius,
                      const math::Vec3& boxPos, const math::Quat& boxRot,
                      const math::Vec3& boxHalf,
                      ContactManifold& out) {
    const math::Quat invRot = math::conjugate(boxRot);
    const math::Vec3 local  = math::rotate(invRot, spherePos - boxPos);

    const math::Vec3 closest{
        clampf(local.x, -boxHalf.x, boxHalf.x),
        clampf(local.y, -boxHalf.y, boxHalf.y),
        clampf(local.z, -boxHalf.z, boxHalf.z)
    };

    const math::Vec3 d = local - closest;
    const float distSq = math::lengthSquared(d);
    if (distSq >= sphereRadius * sphereRadius) return false;

    const float dist = std::sqrt(distSq);
    math::Vec3 normalLocal;
    float penetration;

    if (dist > 1.0e-6f) {
        normalLocal = d / dist;  // box -> sphere (in local space)
        penetration = sphereRadius - dist;
    } else {
        // Sphere center inside box.
        const float px = boxHalf.x - std::fabs(local.x);
        const float py = boxHalf.y - std::fabs(local.y);
        const float pz = boxHalf.z - std::fabs(local.z);
        if (px <= py && px <= pz) {
            normalLocal = { local.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f };
            penetration = sphereRadius + px;
        } else if (py <= pz) {
            normalLocal = { 0.0f, local.y >= 0.0f ? 1.0f : -1.0f, 0.0f };
            penetration = sphereRadius + py;
        } else {
            normalLocal = { 0.0f, 0.0f, local.z >= 0.0f ? 1.0f : -1.0f };
            penetration = sphereRadius + pz;
        }
    }

    // Normal from sphere (A) toward box (B) is -normalLocal (rotated back).
    const math::Vec3 normalWorld = math::rotate(boxRot, -normalLocal);

    math::Vec3 contactLocal;
    if (dist > 1.0e-6f) {
        const math::Vec3 sphereSurface = local - normalLocal * sphereRadius;
        contactLocal = (closest + sphereSurface) * 0.5f;
    } else {
        contactLocal = local;
    }
    const math::Vec3 contactWorld = boxPos + math::rotate(boxRot, contactLocal);

    ContactPoint cp;
    cp.position    = contactWorld;
    cp.normal      = normalWorld;
    cp.penetration = penetration;
    cp.rA          = contactWorld - spherePos;
    cp.rB          = contactWorld - boxPos;

    out.pointCount = 1;
    out.points[0]  = cp;
    return true;
}

// ============================================================================
// Sphere-Capsule
// ============================================================================
bool collideSphereCapsule(const math::Vec3& spherePos, float sphereRadius,
                          const math::Vec3& capPos, const math::Quat& capRot,
                          float capRadius, float capHalfHeight,
                          ContactManifold& out) {
    const math::Vec3 axis = math::rotate(capRot, math::Vec3{ 0.0f, 1.0f, 0.0f });
    const math::Vec3 capCenterOffset = axis * capHalfHeight;
    const math::Vec3 segA = capPos - capCenterOffset;
    const math::Vec3 segB = capPos + capCenterOffset;

    const math::Vec3 closest = closestPointOnSegment(spherePos, segA, segB);
    return collideSphereSphere(spherePos, sphereRadius, closest, capRadius, out);
}

// ============================================================================
// Box-Box (SAT + face clipping for up to 4 contact points)
// ============================================================================
bool collideBoxBox(const math::Vec3& posA, const math::Quat& rotA,
                   const math::Vec3& halfA,
                   const math::Vec3& posB, const math::Quat& rotB,
                   const math::Vec3& halfB,
                   ContactManifold& out) {
    const math::Vec3 axesA[3] = {
        math::rotate(rotA, math::Vec3{ 1.0f, 0.0f, 0.0f }),
        math::rotate(rotA, math::Vec3{ 0.0f, 1.0f, 0.0f }),
        math::rotate(rotA, math::Vec3{ 0.0f, 0.0f, 1.0f })
    };
    const math::Vec3 axesB[3] = {
        math::rotate(rotB, math::Vec3{ 1.0f, 0.0f, 0.0f }),
        math::rotate(rotB, math::Vec3{ 0.0f, 1.0f, 0.0f }),
        math::rotate(rotB, math::Vec3{ 0.0f, 0.0f, 1.0f })
    };

    math::Vec3 mtvAxis;
    float mtvOverlap;
    if (!satBoxBox(posA, axesA, halfA, posB, axesB, halfB, mtvAxis, mtvOverlap)) {
        return false;
    }

    // Determine the reference box: whichever has a face normal most parallel
    // to the MTV axis.
    float bestAlignA = -1.0f;
    int   refAxisA   = 0;
    float refSignA   = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = math::dot(axesA[i], mtvAxis);
        if (std::fabs(d) > bestAlignA) {
            bestAlignA = std::fabs(d);
            refAxisA   = i;
            refSignA   = (d >= 0.0f) ? 1.0f : -1.0f;
        }
    }

    float bestAlignB = -1.0f;
    int   refAxisB   = 0;
    float refSignB   = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = math::dot(axesB[i], -mtvAxis);
        if (std::fabs(d) > bestAlignB) {
            bestAlignB = std::fabs(d);
            refAxisB   = i;
            refSignB   = (d >= 0.0f) ? 1.0f : -1.0f;
        }
    }

    // Pick the reference box with the *better* face alignment (i.e., whose
    // face normal is more parallel to the MTV axis).
    bool refIsA = bestAlignA >= bestAlignB;

    const math::Vec3& refPos   = refIsA ? posA : posB;
    const math::Vec3* refAxes  = refIsA ? axesA : axesB;
    const math::Vec3& refHalf  = refIsA ? halfA : halfB;
    int               refAxis  = refIsA ? refAxisA : refAxisB;
    float             refSign  = refIsA ? refSignA : refSignB;

    const math::Vec3& incPos   = refIsA ? posB : posA;
    const math::Vec3* incAxes  = refIsA ? axesB : axesA;
    const math::Vec3& incHalf  = refIsA ? halfB : halfA;

    // Reference face vertices and normal.
    const math::Vec3 refNormal = refAxes[refAxis] * refSign;
    math::Vec3 refVerts[4];
    boxFaceVertices(refPos, refAxes, refHalf, refAxis, refSign, refVerts);

    // Incident face (of the other box, most anti-parallel to refNormal).
    int incAxis;
    float incSign;
    findIncidentFace(refNormal, incAxes, incAxis, incSign);
    math::Vec3 incVerts[4];
    boxFaceVertices(incPos, incAxes, incHalf, incAxis, incSign, incVerts);

    // Clip incident polygon against the 4 side planes of the reference face.
    const int u = (refAxis + 1) % 3;
    const int v = (refAxis + 2) % 3;
    const math::Vec3 sideU = refAxes[u];
    const math::Vec3 sideV = refAxes[v];
    const float halfU = (&refHalf.x)[u];
    const float halfV = (&refHalf.x)[v];

    // Side planes: keep where dot(±sideU, p) - halfU <= 0, etc.
    math::Vec3 buf1[8], buf2[8];
    int count = 4;
    for (int i = 0; i < 4; ++i) buf1[i] = incVerts[i];

    count = clipPolygonAgainstPlane(buf1, count,  sideU, -halfU, buf2);
    if (count == 0) return false;
    count = clipPolygonAgainstPlane(buf2, count, -sideU, -halfU, buf1);
    if (count == 0) return false;
    count = clipPolygonAgainstPlane(buf1, count,  sideV, -halfV, buf2);
    if (count == 0) return false;
    count = clipPolygonAgainstPlane(buf2, count, -sideV, -halfV, buf1);

    // Reference face plane: dot(refNormal, p - refFacePoint) <= 0 for points
    // on the inner side. Incident vertices below this plane are contacts.
    const math::Vec3 refFaceCenter = refPos + refNormal * (&refHalf.x)[refAxis];
    const float refD = -math::dot(refNormal, refFaceCenter);

    // Collect contacts.
    out.pointCount = 0;
    for (int i = 0; i < count && out.pointCount < 4; ++i) {
        const math::Vec3& p = buf1[i];
        const float dist = math::dot(refNormal, p) + refD;  // >0 means outside
        if (dist > 1.0e-6f) continue;  // not penetrating

        const float penetration = -dist;

        ContactPoint cp;
        cp.position    = p;
        cp.penetration = penetration;

        // Normal must point from A to B.
        // refIsA -> refNormal is A->B; else it is B->A so negate.
        cp.normal = refIsA ? refNormal : -refNormal;
        cp.rA     = p - posA;
        cp.rB     = p - posB;
        out.points[out.pointCount++] = cp;
    }

    if (out.pointCount == 0) {
        // Fallback: single contact at the deepest MTV overlap.
        const math::Vec3 contact = posA + mtvAxis * (mtvOverlap * 0.5f);
        ContactPoint cp;
        cp.position    = contact;
        cp.normal      = mtvAxis;
        cp.penetration = mtvOverlap;
        cp.rA          = contact - posA;
        cp.rB          = contact - posB;
        out.pointCount = 1;
        out.points[0]  = cp;
    }
    return true;
}

// ============================================================================
// Box-Capsule (A = box, B = capsule)
// ============================================================================
bool collideBoxCapsule(const math::Vec3& boxPos, const math::Quat& boxRot,
                       const math::Vec3& boxHalf,
                       const math::Vec3& capPos, const math::Quat& capRot,
                       float capRadius, float capHalfHeight,
                       ContactManifold& out) {
    const math::Vec3 capAxis = math::rotate(capRot, math::Vec3{ 0.0f, 1.0f, 0.0f });
    const math::Vec3 segA = capPos - capAxis * capHalfHeight;
    const math::Vec3 segB = capPos + capAxis * capHalfHeight;

    const math::Quat invBoxRot = math::conjugate(boxRot);
    const math::Vec3 lpA = math::rotate(invBoxRot, segA - boxPos);
    const math::Vec3 lpB = math::rotate(invBoxRot, segB - boxPos);

    const math::Vec3 segDir = lpB - lpA;
    const float segLenSq = math::lengthSquared(segDir);

    // Alternating projection between segment and AABB (at origin).
    // A seed is the segment midpoint clamped to the box.
    math::Vec3 segPoint = (lpA + lpB) * 0.5f;
    math::Vec3 boxPoint{
        clampf(segPoint.x, -boxHalf.x, boxHalf.x),
        clampf(segPoint.y, -boxHalf.y, boxHalf.y),
        clampf(segPoint.z, -boxHalf.z, boxHalf.z)
    };

    for (int iter = 0; iter < 6; ++iter) {
        if (segLenSq > 1.0e-12f) {
            const float t = clampf(math::dot(boxPoint - lpA, segDir) / segLenSq, 0.0f, 1.0f);
            segPoint = lpA + segDir * t;
        } else {
            segPoint = lpA;
        }
        boxPoint = {
            clampf(segPoint.x, -boxHalf.x, boxHalf.x),
            clampf(segPoint.y, -boxHalf.y, boxHalf.y),
            clampf(segPoint.z, -boxHalf.z, boxHalf.z)
        };
    }

    const math::Vec3 d = segPoint - boxPoint;
    const float distSq = math::lengthSquared(d);
    const float rSum = capRadius;
    if (distSq >= rSum * rSum) return false;

    const float dist = std::sqrt(distSq);
    math::Vec3 normalLocal;
    float penetration;

    if (dist > 1.0e-6f) {
        normalLocal = d / dist;  // box -> capsule (in box-local space)
        penetration = rSum - dist;
    } else {
        // Segment point inside box.
        const float px = boxHalf.x - std::fabs(segPoint.x);
        const float py = boxHalf.y - std::fabs(segPoint.y);
        const float pz = boxHalf.z - std::fabs(segPoint.z);
        if (px <= py && px <= pz) {
            normalLocal = { segPoint.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f };
            penetration = rSum + px;
        } else if (py <= pz) {
            normalLocal = { 0.0f, segPoint.y >= 0.0f ? 1.0f : -1.0f, 0.0f };
            penetration = rSum + py;
        } else {
            normalLocal = { 0.0f, 0.0f, segPoint.z >= 0.0f ? 1.0f : -1.0f };
            penetration = rSum + pz;
        }
    }

    // Normal A (box) -> B (capsule) is the box->capsule direction.
    const math::Vec3 normalWorld = math::rotate(boxRot, normalLocal);

    // Contact point: on the capsule surface toward the box (or inside box).
    const math::Vec3 contactLocal =
        (dist > 1.0e-6f)
            ? boxPoint + normalLocal * (dist * 0.5f)  // midpoint of overlap
            : segPoint;
    const math::Vec3 contactWorld = boxPos + math::rotate(boxRot, contactLocal);

    ContactPoint cp;
    cp.position    = contactWorld;
    cp.normal      = normalWorld;
    cp.penetration = penetration;
    cp.rA          = contactWorld - boxPos;
    cp.rB          = contactWorld - capPos;

    out.pointCount = 1;
    out.points[0]  = cp;
    return true;
}

// ============================================================================
// Capsule-Capsule
// ============================================================================
bool collideCapsuleCapsule(const math::Vec3& pA, const math::Quat& rotA,
                           float rA, float halfA,
                           const math::Vec3& pB, const math::Quat& rotB,
                           float rB, float halfB,
                           ContactManifold& out) {
    const math::Vec3 axisA = math::rotate(rotA, math::Vec3{ 0.0f, 1.0f, 0.0f });
    const math::Vec3 axisB = math::rotate(rotB, math::Vec3{ 0.0f, 1.0f, 0.0f });

    const math::Vec3 a0 = pA - axisA * halfA;
    const math::Vec3 a1 = pA + axisA * halfA;
    const math::Vec3 b0 = pB - axisB * halfB;
    const math::Vec3 b1 = pB + axisB * halfB;

    float s, t;
    closestPointsSegments(a0, a1, b0, b1, s, t);

    const math::Vec3 cA = a0 + (a1 - a0) * s;
    const math::Vec3 cB = b0 + (b1 - b0) * t;

    const math::Vec3 d = cB - cA;
    const float distSq = math::lengthSquared(d);
    const float rSum = rA + rB;
    if (distSq >= rSum * rSum) return false;

    const float dist = std::sqrt(distSq);
    math::Vec3 normal;
    if (dist > 1.0e-6f) normal = d / dist;
    else normal = math::Vec3{ 0.0f, 1.0f, 0.0f };

    const float penetration = rSum - dist;
    const math::Vec3 contact = cA + normal * (rA - penetration * 0.5f);

    ContactPoint cp;
    cp.position    = contact;
    cp.normal      = normal;
    cp.penetration = penetration;
    cp.rA          = contact - pA;
    cp.rB          = contact - pB;

    out.pointCount = 1;
    out.points[0]  = cp;
    return true;
}

// ============================================================================
// collideShapes dispatch
// ============================================================================
bool collideShapes(const math::Vec3& posA, const math::Quat& rotA, const Shape& shapeA,
                   const math::Vec3& posB, const math::Quat& rotB, const Shape& shapeB,
                   ContactManifold& outManifold) {
    // Canonical order: Sphere < Box < Capsule
    bool swapped = false;
    const Shape* sA = &shapeA;
    const Shape* sB = &shapeB;
    math::Vec3 pA = posA, pB = posB;
    math::Quat rA = rotA, rB = rotB;

    if (static_cast<uint32_t>(shapeA.type) > static_cast<uint32_t>(shapeB.type)) {
        swapped = true;
        std::swap(sA, sB);
        std::swap(pA, pB);
        std::swap(rA, rB);
    }

    bool hit = false;
    switch (sA->type) {
        case ShapeType::Sphere:
            if (sB->type == ShapeType::Sphere) {
                hit = collideSphereSphere(pA, sA->radius, pB, sB->radius, outManifold);
            } else if (sB->type == ShapeType::Box) {
                hit = collideSphereBox(pA, sA->radius, pB, rB, sB->halfExtents, outManifold);
            } else {  // Capsule
                hit = collideSphereCapsule(pA, sA->radius, pB, rB,
                                           sB->radius, sB->halfHeight, outManifold);
            }
            break;
        case ShapeType::Box:
            if (sB->type == ShapeType::Box) {
                hit = collideBoxBox(pA, rA, sA->halfExtents,
                                    pB, rB, sB->halfExtents, outManifold);
            } else {  // Capsule
                hit = collideBoxCapsule(pA, rA, sA->halfExtents,
                                        pB, rB, sB->radius, sB->halfHeight, outManifold);
            }
            break;
        case ShapeType::Capsule:
            // Only possible when both are capsules
            hit = collideCapsuleCapsule(pA, rA, sA->radius, sA->halfHeight,
                                        pB, rB, sB->radius, sB->halfHeight, outManifold);
            break;
    }

    if (swapped && hit) {
        for (int i = 0; i < outManifold.pointCount; ++i) {
            outManifold.points[i].normal = -outManifold.points[i].normal;
        }
    }
    return hit;
}

// ============================================================================
// Raycasts
// ============================================================================
RaycastHit raycastSphere(const math::Vec3& origin, const math::Vec3& dir,
                         const math::Vec3& center, float radius,
                         float maxDistance) {
    RaycastHit hit;
    const math::Vec3 oc = origin - center;
    const float a = math::dot(dir, dir);
    const float b = 2.0f * math::dot(oc, dir);
    const float c = math::dot(oc, oc) - radius * radius;
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return hit;

    const float sq = std::sqrt(disc);
    const float t0 = (-b - sq) / (2.0f * a);
    const float t1 = (-b + sq) / (2.0f * a);

    float t;
    if (t0 > 1.0e-6f) t = t0;
    else if (t1 > 1.0e-6f) t = t1;
    else return hit;

    if (t > maxDistance) return hit;

    hit.hit   = true;
    hit.t     = t;
    hit.point = origin + dir * t;
    hit.normal = math::normalize(hit.point - center);
    return hit;
}

RaycastHit raycastAABB(const math::Vec3& origin, const math::Vec3& dir,
                       const AABB& box, float maxDistance) {
    RaycastHit hit;

    float tmin = 0.0f;
    float tmax = maxDistance;
    int   hitAxis = -1;
    float hitSign = 0.0f;

    const float o[3] = { origin.x, origin.y, origin.z };
    const float d[3] = { dir.x, dir.y, dir.z };
    const float bmin[3] = { box.min.x, box.min.y, box.min.z };
    const float bmax[3] = { box.max.x, box.max.y, box.max.z };

    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1.0e-8f) {
            if (o[i] < bmin[i] || o[i] > bmax[i]) return hit;
            continue;
        }
        float t1 = (bmin[i] - o[i]) / d[i];
        float t2 = (bmax[i] - o[i]) / d[i];
        float sign = -1.0f;
        if (t1 > t2) { std::swap(t1, t2); sign = 1.0f; }

        if (t1 > tmin) { tmin = t1; hitAxis = i; hitSign = sign; }
        if (t2 < tmax) tmax = t2;

        if (tmin > tmax) return hit;
    }

    // If no slab advanced tmin, the origin is either inside the box or the
    // ray never enters it going forward. In the inside case we still want a
    // valid hit (convention: t = 0, point at origin, normal pointing back
    // toward the ray origin — i.e. the opposite of the exit-face normal).
    if (hitAxis < 0) {
        float bestT = 1.0e30f;
        int   bestAxis = 0;
        float bestSign = 1.0f;
        for (int i = 0; i < 3; ++i) {
            if (std::fabs(d[i]) < 1.0e-8f) continue;
            const float tExit = (d[i] > 0.0f) ? (bmax[i] - o[i]) / d[i]
                                              : (bmin[i] - o[i]) / d[i];
            if (tExit > 0.0f && tExit < bestT) {
                bestT    = tExit;
                bestAxis = i;
                bestSign = (d[i] > 0.0f) ? 1.0f : -1.0f;
            }
        }
        if (bestT > maxDistance) return hit;  // exit beyond maxDistance → miss

        hit.hit    = true;
        hit.t      = 0.0f;
        hit.point  = origin;
        hit.normal = { 0.0f, 0.0f, 0.0f };
        (&hit.normal.x)[bestAxis] = -bestSign;
        return hit;
    }

    if (tmin < 0.0f) return hit;

    hit.hit   = true;
    hit.t     = tmin;
    hit.point = origin + dir * tmin;
    hit.normal = { 0.0f, 0.0f, 0.0f };
    (&hit.normal.x)[hitAxis] = hitSign;
    return hit;
}

RaycastHit raycastBox(const math::Vec3& origin, const math::Vec3& dir,
                      const math::Vec3& boxPos, const math::Quat& boxRot,
                      const math::Vec3& halfExtents, float maxDistance) {
    const math::Quat invRot = math::conjugate(boxRot);
    const math::Vec3 localOrigin = math::rotate(invRot, origin - boxPos);
    const math::Vec3 localDir    = math::rotate(invRot, dir);

    AABB localBox;
    localBox.min = -halfExtents;
    localBox.max =  halfExtents;

    RaycastHit localHit = raycastAABB(localOrigin, localDir, localBox, maxDistance);
    if (!localHit.hit) return localHit;

    RaycastHit hit;
    hit.hit    = true;
    hit.t      = localHit.t;
    hit.point  = origin + dir * localHit.t;
    hit.normal = math::rotate(boxRot, localHit.normal);
    return hit;
}

RaycastHit raycastCapsule(const math::Vec3& origin, const math::Vec3& dir,
                          const math::Vec3& capPos, const math::Quat& capRot,
                          float radius, float halfHeight, float maxDistance) {
    // Exact ray-capsule intersection: decompose into a finite cylinder (side
    // surface) and two end spheres, and take the nearest valid hit.
    const float dirLen = math::length(dir);
    if (dirLen < 1.0e-8f) return RaycastHit{};

    const math::Vec3  d   = dir / dirLen;
    const float       maxT = maxDistance / dirLen;

    const math::Vec3 axis = math::normalize(math::rotate(capRot, math::Vec3{ 0.0f, 1.0f, 0.0f }));
    const math::Vec3 a0   = capPos - axis * halfHeight;  // end-cap sphere A center
    const math::Vec3 a1   = capPos + axis * halfHeight;  // end-cap sphere B center

    RaycastHit best;
    best.hit = false;
    best.t   = maxT;

    // (1) Infinite cylinder side, clipped to the segment span [-halfHeight, +halfHeight].
    const math::Vec3 oc   = origin - capPos;
    const float      ocAx = math::dot(oc, axis);
    const float      dAx  = math::dot(d,  axis);
    const math::Vec3 ocPerp = oc - axis * ocAx;
    const math::Vec3 dPerp  = d  - axis * dAx;

    const float A = math::dot(dPerp, dPerp);
    const float B = 2.0f * math::dot(ocPerp, dPerp);
    const float C = math::dot(ocPerp, ocPerp) - radius * radius;

    // Note: when A is tiny the ray is (near-)parallel to the capsule axis;
    // the cylindrical side is degenerate for such rays, so we skip the
    // quadratic and let the end-sphere tests handle any hit.
    float cylT[2] = { 1.0e30f, 1.0e30f };
    if (A > 1.0e-8f) {
        const float disc = B * B - 4.0f * A * C;
        if (disc >= 0.0f) {
            const float sq = std::sqrt(disc);
            cylT[0] = (-B - sq) / (2.0f * A);
            cylT[1] = (-B + sq) / (2.0f * A);
        }
    }

    for (int k = 0; k < 2; ++k) {
        const float t = cylT[k];
        if (t < 0.0f || t > best.t) continue;

        const math::Vec3 p     = origin + d * t;
        const float      along = math::dot(p - capPos, axis);
        if (along < -halfHeight || along > halfHeight) continue;

        best.hit    = true;
        best.t      = t;
        best.point  = p;
        best.normal = math::normalize((p - capPos) - axis * along);  // radial outward
        break;  // entry surface is the nearest one
    }

    // (2) End-cap spheres.
    auto trySphere = [&](const math::Vec3& center) {
        const RaycastHit sh = raycastSphere(origin, d, center, radius, best.t);
        if (sh.hit) {
            best.hit    = true;
            best.t      = sh.t;
            best.point  = sh.point;
            best.normal = sh.normal;
        }
    };
    trySphere(a0);
    trySphere(a1);

    // Convert t back into the caller's (un-normalized) dir scale.
    if (best.hit) best.t = best.t * dirLen;
    return best;
}

RaycastHit raycastShape(const math::Vec3& origin, const math::Vec3& dir,
                        const math::Vec3& position, const math::Quat& orientation,
                        const Shape& shape, float maxDistance) {
    switch (shape.type) {
        case ShapeType::Sphere:
            return raycastSphere(origin, dir, position, shape.radius, maxDistance);
        case ShapeType::Box:
            return raycastBox(origin, dir, position, orientation,
                              shape.halfExtents, maxDistance);
        case ShapeType::Capsule:
            return raycastCapsule(origin, dir, position, orientation,
                                  shape.radius, shape.halfHeight, maxDistance);
    }
    return RaycastHit{};
}

} // namespace physics
} // namespace be
