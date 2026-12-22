#ifndef BE_MATH_TYPES_HPP
#define BE_MATH_TYPES_HPP

/* ============================================================================
 * Basicengine - math types
 * ----------------------------------------------------------------------------
 * Pure C++17, zero OS / JNI / Win32 / Cocoa / Metal / ObjC headers.
 * Column-major matrices (OpenGL right-handed convention):
 *
 *     m[c * 4 + r]  == element at row r, column c
 *
 * Heavy operations (lookAt / perspective / ortho / quatToMat4 / invert) are
 * declared here and implemented in src/vec_mat_quat.cpp, exported via BE_API.
 * ========================================================================== */

#include "platform/export.h"

#include <cmath>

namespace be {
namespace math {

// ============================================================================
// Constants
// ============================================================================
constexpr float PI         = 3.14159265358979323846f;
constexpr float TWO_PI     = 2.0f * PI;
constexpr float HALF_PI    = 0.5f * PI;
constexpr float QUARTER_PI = 0.25f * PI;
constexpr float DEG_TO_RAD = PI / 180.0f;
constexpr float RAD_TO_DEG = 180.0f / PI;
constexpr float EPSILON    = 1.0e-6f;

// ============================================================================
// Scalar helpers
// ============================================================================
inline float radians(float deg) { return deg * DEG_TO_RAD; }
inline float degrees(float rad) { return rad * RAD_TO_DEG; }

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// ============================================================================
// Vec2
// ============================================================================
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    explicit Vec2(float s)   : x(s),  y(s)  {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s)       const { return {x * s,   y * s};   }
    Vec2 operator/(float s)       const { return {x / s,   y / s};   }
    Vec2 operator-()              const { return {-x, -y}; }

    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s)       { x *= s;   y *= s;   return *this; }
    Vec2& operator/=(float s)       { x /= s;   y /= s;   return *this; }

    bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }
    bool operator!=(const Vec2& o) const { return !(*this == o); }
};

inline Vec2 operator*(float s, const Vec2& v) { return v * s; }

inline float dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
inline float lengthSquared(const Vec2& v)      { return dot(v, v); }
inline float length(const Vec2& v)             { return std::sqrt(lengthSquared(v)); }
inline Vec2  normalize(const Vec2& v) {
    const float len = length(v);
    return len > EPSILON ? v / len : Vec2{};
}
inline float distance(const Vec2& a, const Vec2& b) { return length(b - a); }
inline Vec2  lerp(const Vec2& a, const Vec2& b, float t) { return a + (b - a) * t; }
inline Vec2  clamp(const Vec2& v, const Vec2& lo, const Vec2& hi) {
    return { clampf(v.x, lo.x, hi.x), clampf(v.y, lo.y, hi.y) };
}

// ============================================================================
// Vec3
// ============================================================================
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    explicit Vec3(float s)             : x(s),  y(s),  z(s)  {}
    Vec3(const Vec2& v, float z_)      : x(v.x), y(v.y), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s)       const { return {x * s,   y * s,   z * s};   }
    Vec3 operator/(float s)       const { return {x / s,   y / s,   z / s};   }
    Vec3 operator-()              const { return {-x, -y, -z}; }

    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s)       { x *= s;   y *= s;   z *= s;   return *this; }
    Vec3& operator/=(float s)       { x /= s;   y /= s;   z /= s;   return *this; }

    bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
    bool operator!=(const Vec3& o) const { return !(*this == o); }

    Vec2 xy() const { return {x, y}; }
    Vec2 xz() const { return {x, z}; }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}
inline float lengthSquared(const Vec3& v) { return dot(v, v); }
inline float length(const Vec3& v)        { return std::sqrt(lengthSquared(v)); }
inline Vec3  normalize(const Vec3& v) {
    const float len = length(v);
    return len > EPSILON ? v / len : Vec3{};
}
inline float distance(const Vec3& a, const Vec3& b) { return length(b - a); }
inline Vec3  lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3  clamp(const Vec3& v, const Vec3& lo, const Vec3& hi) {
    return {
        clampf(v.x, lo.x, hi.x),
        clampf(v.y, lo.y, hi.y),
        clampf(v.z, lo.z, hi.z)
    };
}

// ============================================================================
// Vec4
// ============================================================================
struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;

    Vec4() = default;
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    explicit Vec4(float s)                       : x(s),  y(s),  z(s),  w(s)  {}
    Vec4(const Vec3& v, float w_)                : x(v.x), y(v.y), z(v.z), w(w_) {}

    Vec4 operator+(const Vec4& o) const { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    Vec4 operator-(const Vec4& o) const { return {x - o.x, y - o.y, z - o.z, w - o.w}; }
    Vec4 operator*(float s)       const { return {x * s,   y * s,   z * s,   w * s};   }
    Vec4 operator/(float s)       const { return {x / s,   y / s,   z / s,   w / s};   }
    Vec4 operator-()              const { return {-x, -y, -z, -w}; }

    Vec4& operator+=(const Vec4& o) { x += o.x; y += o.y; z += o.z; w += o.w; return *this; }
    Vec4& operator-=(const Vec4& o) { x -= o.x; y -= o.y; z -= o.z; w -= o.w; return *this; }
    Vec4& operator*=(float s)       { x *= s;   y *= s;   z *= s;   w *= s;   return *this; }
    Vec4& operator/=(float s)       { x /= s;   y /= s;   z /= s;   w /= s;   return *this; }

    bool operator==(const Vec4& o) const { return x == o.x && y == o.y && z == o.z && w == o.w; }
    bool operator!=(const Vec4& o) const { return !(*this == o); }

    Vec3 xyz() const { return {x, y, z}; }
};

inline Vec4 operator*(float s, const Vec4& v) { return v * s; }

inline float dot(const Vec4& a, const Vec4& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
inline float lengthSquared(const Vec4& v) { return dot(v, v); }
inline float length(const Vec4& v)        { return std::sqrt(lengthSquared(v)); }
inline Vec4  normalize(const Vec4& v) {
    const float len = length(v);
    return len > EPSILON ? v / len : Vec4{};
}
inline Vec4 lerp(const Vec4& a, const Vec4& b, float t) { return a + (b - a) * t; }

// ============================================================================
// Quat  (unit quaternion; x,y,z vector part, w scalar part)
// ============================================================================
struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    Quat() = default;
    Quat(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    static Quat identity() { return {0.0f, 0.0f, 0.0f, 1.0f}; }

    static Quat fromAxisAngle(const Vec3& axisIn, float angleRad) {
        const Vec3  axis = normalize(axisIn);
        const float half = angleRad * 0.5f;
        const float s    = std::sin(half);
        return { axis.x * s, axis.y * s, axis.z * s, std::cos(half) };
    }

    Quat operator+(const Quat& o) const { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    Quat operator-(const Quat& o) const { return {x - o.x, y - o.y, z - o.z, w - o.w}; }
    Quat operator*(float s)       const { return {x * s,   y * s,   z * s,   w * s};   }
    Quat operator/(float s)       const { return {x / s,   y / s,   z / s,   w / s};   }
    Quat operator-()              const { return {-x, -y, -z, -w}; }

    bool operator==(const Quat& o) const { return x == o.x && y == o.y && z == o.z && w == o.w; }
    bool operator!=(const Quat& o) const { return !(*this == o); }
};

inline Quat operator*(float s, const Quat& q) { return q * s; }

// Hamilton product: a * b applies b first, then a.
inline Quat operator*(const Quat& a, const Quat& b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
    };
}

inline float dot(const Quat& a, const Quat& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
inline float lengthSquared(const Quat& q) { return dot(q, q); }
inline float length(const Quat& q)        { return std::sqrt(lengthSquared(q)); }
inline Quat  normalize(const Quat& q) {
    const float len = length(q);
    return len > EPSILON ? q / len : Quat::identity();
}
inline Quat conjugate(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

inline Quat inverse(const Quat& q) {
    const float lenSq = lengthSquared(q);
    if (lenSq < EPSILON) return Quat::identity();
    const float inv = 1.0f / lenSq;
    return { -q.x * inv, -q.y * inv, -q.z * inv, q.w * inv };
}

// Rotate vector v by quaternion q.
inline Vec3 rotate(const Quat& q, const Vec3& v) {
    const Vec3 qv{ q.x, q.y, q.z };
    const Vec3 t = cross(qv, v) * 2.0f;
    return v + t * q.w + cross(qv, t);
}

inline Quat lerp(const Quat& a, const Quat& b, float t) {
    return normalize(a + (b - a) * t);
}

inline Quat slerp(const Quat& a, const Quat& bIn, float t) {
    Quat b = bIn;
    float cosTheta = dot(a, b);
    if (cosTheta < 0.0f) {
        cosTheta = -cosTheta;
        b = -b;
    }
    if (cosTheta > 1.0f - EPSILON) {
        return normalize(a + (b - a) * t);
    }
    const float theta    = std::acos(clampf(cosTheta, -1.0f, 1.0f));
    const float sinTheta = std::sin(theta);
    const float w1       = std::sin((1.0f - t) * theta) / sinTheta;
    const float w2       = std::sin(t * theta) / sinTheta;
    return a * w1 + b * w2;
}

// ============================================================================
// Mat4 — column-major, right-handed (OpenGL)
//   m[c * 4 + r] == row r, column c
// ============================================================================
struct Mat4 {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    float&       at(int row, int col)       { return m[col * 4 + row]; }
    const float& at(int row, int col) const { return m[col * 4 + row]; }

    static Mat4 identity() { return Mat4{}; }

    static Mat4 zero() {
        Mat4 r;
        for (float& v : r.m) v = 0.0f;
        return r;
    }

    static Mat4 translation(const Vec3& t) {
        Mat4 r;
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }

    static Mat4 scale(const Vec3& s) {
        Mat4 r;
        r.m[0]  = s.x;
        r.m[5]  = s.y;
        r.m[10] = s.z;
        return r;
    }
    static Mat4 scale(float s) { return Mat4::scale(Vec3{ s, s, s }); }

    static Mat4 rotationAxis(const Vec3& axisIn, float angleRad) {
        const Vec3  axis = normalize(axisIn);
        const float c    = std::cos(angleRad);
        const float s    = std::sin(angleRad);
        const float t    = 1.0f - c;
        const float x = axis.x, y = axis.y, z = axis.z;

        Mat4 r;
        r.m[0]  = t * x * x + c;
        r.m[1]  = t * x * y + s * z;
        r.m[2]  = t * x * z - s * y;
        r.m[4]  = t * x * y - s * z;
        r.m[5]  = t * y * y + c;
        r.m[6]  = t * y * z + s * x;
        r.m[8]  = t * x * z + s * y;
        r.m[9]  = t * y * z - s * x;
        r.m[10] = t * z * z + c;
        return r;
    }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[k * 4 + row] * b.m[c * 4 + k];
            }
            r.m[c * 4 + row] = sum;
        }
    }
    return r;
}

inline Vec4 operator*(const Mat4& m, const Vec4& v) {
    return {
        m.m[0]  * v.x + m.m[4]  * v.y + m.m[8]  * v.z + m.m[12] * v.w,
        m.m[1]  * v.x + m.m[5]  * v.y + m.m[9]  * v.z + m.m[13] * v.w,
        m.m[2]  * v.x + m.m[6]  * v.y + m.m[10] * v.z + m.m[14] * v.w,
        m.m[3]  * v.x + m.m[7]  * v.y + m.m[11] * v.z + m.m[15] * v.w
    };
}

inline Vec3 transformPoint(const Mat4& m, const Vec3& p) {
    return {
        m.m[0]  * p.x + m.m[4]  * p.y + m.m[8]  * p.z + m.m[12],
        m.m[1]  * p.x + m.m[5]  * p.y + m.m[9]  * p.z + m.m[13],
        m.m[2]  * p.x + m.m[6]  * p.y + m.m[10] * p.z + m.m[14]
    };
}

inline Vec3 transformDirection(const Mat4& m, const Vec3& d) {
    return {
        m.m[0]  * d.x + m.m[4]  * d.y + m.m[8]  * d.z,
        m.m[1]  * d.x + m.m[5]  * d.y + m.m[9]  * d.z,
        m.m[2]  * d.x + m.m[6]  * d.y + m.m[10] * d.z
    };
}

inline Mat4 transpose(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            r.m[c * 4 + row] = a.m[row * 4 + c];
        }
    }
    return r;
}

// ============================================================================
// Heavy operations — defined in src/vec_mat_quat.cpp
// ============================================================================
BE_API Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up);
BE_API Mat4 perspective(float fovYRadians, float aspect, float nearZ, float farZ);
BE_API Mat4 ortho(float left, float right, float bottom, float top,
                  float nearZ, float farZ);
BE_API Mat4 quatToMat4(const Quat& q);
BE_API Mat4 invert(const Mat4& m);

// ============================================================================
// Ray / Plane helpers
// ============================================================================
struct Ray {
    Vec3 origin;
    Vec3 direction;
};

struct Plane {
    Vec3  normal;
    float d = 0.0f;   // n . p + d = 0
};

inline Vec3 rayAt(const Ray& r, float t) { return r.origin + r.direction * t; }

inline bool rayPlaneIntersect(const Ray& r, const Plane& p, float& tOut) {
    const float denom = dot(p.normal, r.direction);
    if (std::fabs(denom) < EPSILON) return false;
    tOut = -(dot(p.normal, r.origin) + p.d) / denom;
    return true;
}

inline float signedDistanceToPlane(const Plane& p, const Vec3& pt) {
    return dot(p.normal, pt) + p.d;
}

} // namespace math
} // namespace be

#endif // BE_MATH_TYPES_HPP
