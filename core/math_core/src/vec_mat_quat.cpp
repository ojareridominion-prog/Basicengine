/* ============================================================================
 * Basicengine - math core: heavy matrix / quaternion operations
 * ----------------------------------------------------------------------------
 * Pure C++17, no OS headers. Deterministic, no allocations.
 * Exported with BE_API (see platform/export.h).
 * ========================================================================== */

#include "be/math/types.hpp"

#include <cmath>

namespace be {
namespace math {

// ----------------------------------------------------------------------------
// Right-handed look-at matrix (OpenGL convention).
//   eye    : camera position in world space
//   center : point the camera is looking at
//   up     : world up hint (need not be normalized; must not be parallel to fwd)
// ----------------------------------------------------------------------------
Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
    const Vec3 f = normalize(center - eye);       // forward (into screen)
    const Vec3 s = normalize(cross(f, up));       // right
    const Vec3 u = cross(s, f);                   // corrected up

    Mat4 r;
    r.m[0]  =  s.x;  r.m[4]  =  s.y;  r.m[8]  =  s.z;  r.m[12] = -dot(s, eye);
    r.m[1]  =  u.x;  r.m[5]  =  u.y;  r.m[9]  =  u.z;  r.m[13] = -dot(u, eye);
    r.m[2]  = -f.x;  r.m[6]  = -f.y;  r.m[10] = -f.z;  r.m[14] =  dot(f, eye);
    r.m[3]  = 0.0f;  r.m[7]  = 0.0f;  r.m[11] = 0.0f;  r.m[15] =  1.0f;
    return r;
}

// ----------------------------------------------------------------------------
// Right-handed perspective projection (OpenGL depth range [-1, 1]).
// ----------------------------------------------------------------------------
Mat4 perspective(float fovYRadians, float aspect, float nearZ, float farZ) {
    Mat4 r;
    for (float& v : r.m) v = 0.0f;

    const float f = 1.0f / std::tan(fovYRadians * 0.5f);
    r.m[0]  = f / aspect;
    r.m[5]  = f;
    r.m[10] = (farZ + nearZ) / (nearZ - farZ);
    r.m[11] = -1.0f;
    r.m[14] = (2.0f * farZ * nearZ) / (nearZ - farZ);
    return r;
}

// ----------------------------------------------------------------------------
// Right-handed orthographic projection (OpenGL depth range [-1, 1]).
// ----------------------------------------------------------------------------
Mat4 ortho(float left, float right, float bottom, float top,
           float nearZ, float farZ) {
    Mat4 r;
    for (float& v : r.m) v = 0.0f;

    r.m[0]  =  2.0f / (right - left);
    r.m[5]  =  2.0f / (top - bottom);
    r.m[10] = -2.0f / (farZ - nearZ);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom)   / (top - bottom);
    r.m[14] = -(farZ + nearZ)   / (farZ - nearZ);
    r.m[15] = 1.0f;
    return r;
}

// ----------------------------------------------------------------------------
// Unit quaternion -> 3x3 rotation embedded in a 4x4 matrix.
// ----------------------------------------------------------------------------
Mat4 quatToMat4(const Quat& q) {
    const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

    Mat4 r;
    r.m[0]  = 1.0f - 2.0f * (yy + zz);
    r.m[1]  =        2.0f * (xy + wz);
    r.m[2]  =        2.0f * (xz - wy);
    r.m[3]  = 0.0f;

    r.m[4]  =        2.0f * (xy - wz);
    r.m[5]  = 1.0f - 2.0f * (xx + zz);
    r.m[6]  =        2.0f * (yz + wx);
    r.m[7]  = 0.0f;

    r.m[8]  =        2.0f * (xz + wy);
    r.m[9]  =        2.0f * (yz - wx);
    r.m[10] = 1.0f - 2.0f * (xx + yy);
    r.m[11] = 0.0f;

    r.m[12] = 0.0f;
    r.m[13] = 0.0f;
    r.m[14] = 0.0f;
    r.m[15] = 1.0f;
    return r;
}

// ----------------------------------------------------------------------------
// General 4x4 inverse via cofactors (column-major storage).
// Returns identity when the matrix is singular (|det| < EPSILON) so callers
// get a deterministic, non-NaN result.
// ----------------------------------------------------------------------------
Mat4 invert(const Mat4& mat) {
    const float* m = mat.m;
    Mat4  r;
    float* inv = r.m;

    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15]
             + m[9]*m[7]*m[14]  + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15]
             - m[8]*m[7]*m[14]  - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15]
             + m[8]*m[7]*m[13]  + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14]
             - m[8]*m[6]*m[13]  - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];

    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15]
             - m[9]*m[3]*m[14]  - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15]
             + m[8]*m[3]*m[14]  + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15]
             - m[8]*m[3]*m[13]  - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14]
             + m[8]*m[2]*m[13]  + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];

    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15]
             + m[5]*m[3]*m[14]  + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15]
             - m[4]*m[3]*m[14]  - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15]
             + m[4]*m[3]*m[13]  + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14]
             - m[4]*m[2]*m[13]  - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];

    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11]
             - m[5]*m[3]*m[10]  - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11]
             + m[4]*m[3]*m[10]  + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11]
             - m[4]*m[3]*m[9]   - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10]
             + m[4]*m[2]*m[9]   + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];

    const float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (std::fabs(det) < EPSILON) {
        return Mat4::identity();
    }
    const float invDet = 1.0f / det;
    for (int i = 0; i < 16; ++i) {
        inv[i] *= invDet;
    }
    return r;
}

} // namespace math
} // namespace be
