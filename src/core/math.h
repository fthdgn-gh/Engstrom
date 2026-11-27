#pragma once

// Minimal 3D maths for the viewer and scene code.
//
// Conventions match the game's files (docs/formats/boh-model.md):
//   - left-handed: x right, y up, z forward; units are centimetres;
//   - matrices are stored row-major and transform column vectors
//     (p' = M * p), so the translation sits in elements 3, 7 and 11;
//   - projection maps depth to 0..1 (Direct3D, Metal, SDL GPU).

#include <cmath>

namespace core {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 normalize(Vec3 v) {
    const float len = std::sqrt(dot(v, v));
    return len > 0 ? v * (1.0f / len) : v;
}

struct Mat4 {
    float m[16];  // row-major: m[row * 4 + column]

    static Mat4 identity() { return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}; }

    static Mat4 fromArray(const float values[16]) {
        Mat4 r;
        for (int i = 0; i < 16; ++i) r.m[i] = values[i];
        return r;
    }

    static Mat4 translation(Vec3 t) {
        Mat4 r = identity();
        r.m[3] = t.x;
        r.m[7] = t.y;
        r.m[11] = t.z;
        return r;
    }

    // Rotation about the vertical (y) axis: +z turns towards +x as the angle grows.
    static Mat4 rotationY(float radians) {
        const float c = std::cos(radians), s = std::sin(radians);
        return {{c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1}};
    }

    // Rotation about the x axis: +y turns towards +z as the angle grows (a
    // wheel rolling forwards).
    static Mat4 rotationX(float radians) {
        const float c = std::cos(radians), s = std::sin(radians);
        return {{1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1}};
    }

    // Left-handed perspective, depth 0..1. `fovY` in radians.
    static Mat4 perspective(float fovY, float aspect, float zNear, float zFar) {
        const float yScale = 1.0f / std::tan(fovY * 0.5f);
        const float xScale = yScale / aspect;
        const float zRange = zFar / (zFar - zNear);
        return {{xScale, 0, 0, 0, 0, yScale, 0, 0, 0, 0, zRange, -zNear * zRange, 0, 0, 1, 0}};
    }

    // Left-handed orthographic projection, depth 0..1 over near..far:
    // `halfWidth` and `halfHeight` units each side of the axis.
    static Mat4 orthographic(float halfWidth, float halfHeight, float zNear, float zFar) {
        const float zScale = 1.0f / (zFar - zNear);
        return {{1.0f / halfWidth, 0, 0, 0, 0, 1.0f / halfHeight, 0, 0, 0, 0, zScale, -zNear * zScale, 0, 0, 0, 1}};
    }

    // Left-handed view matrix looking from `eye` at `target`.
    static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
        const Vec3 z = normalize(target - eye);
        const Vec3 x = normalize(cross(up, z));
        const Vec3 y = cross(z, x);
        return {{x.x, x.y, x.z, -dot(x, eye), y.x, y.y, y.z, -dot(y, eye), z.x, z.y, z.z, -dot(z, eye), 0, 0, 0, 1}};
    }

    Vec3 transformPoint(Vec3 p) const {
        return {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7],
                m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
    }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            float sum = 0;
            for (int k = 0; k < 4; ++k) sum += a.m[row * 4 + k] * b.m[k * 4 + col];
            r.m[row * 4 + col] = sum;
        }
    }
    return r;
}

// The inverse of an affine transform (bottom row 0 0 0 1; any scale or
// shear, not singular): world to local for a placed node.
inline Mat4 affineInverse(const Mat4& a) {
    const float* m = a.m;
    const float c00 = m[5] * m[10] - m[6] * m[9], c01 = m[2] * m[9] - m[1] * m[10], c02 = m[1] * m[6] - m[2] * m[5];
    const float c10 = m[6] * m[8] - m[4] * m[10], c11 = m[0] * m[10] - m[2] * m[8], c12 = m[2] * m[4] - m[0] * m[6];
    const float c20 = m[4] * m[9] - m[5] * m[8], c21 = m[1] * m[8] - m[0] * m[9], c22 = m[0] * m[5] - m[1] * m[4];
    const float det = m[0] * c00 + m[1] * c10 + m[2] * c20;
    const float k = det != 0.0f ? 1.0f / det : 0.0f;
    Mat4 r = Mat4::identity();
    const float inv[9] = {c00 * k, c01 * k, c02 * k, c10 * k, c11 * k, c12 * k, c20 * k, c21 * k, c22 * k};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) r.m[row * 4 + col] = inv[row * 3 + col];
        r.m[row * 4 + 3] = -(inv[row * 3] * m[3] + inv[row * 3 + 1] * m[7] + inv[row * 3 + 2] * m[11]);
    }
    return r;
}

// A rigid placement between `a` (t = 0) and `b` (t = 1): the position
// lerped, the axes lerped and made orthonormal again (as good as a slerp
// for the small turn of a physics step; keeps the axes' handedness).
inline Mat4 blendPlacement(const Mat4& a, const Mat4& b, float t) {
    Mat4 r = a;
    for (int i = 0; i < 12; ++i) r.m[i] = a.m[i] + (b.m[i] - a.m[i]) * t;
    const Vec3 z = normalize({r.m[2], r.m[6], r.m[10]});
    Vec3 y = {r.m[1], r.m[5], r.m[9]};
    y = normalize(y - z * dot(y, z));
    Vec3 x = {r.m[0], r.m[4], r.m[8]};
    x = normalize(x - z * dot(x, z) - y * dot(x, y));
    r.m[0] = x.x, r.m[4] = x.y, r.m[8] = x.z;
    r.m[1] = y.x, r.m[5] = y.y, r.m[9] = y.z;
    r.m[2] = z.x, r.m[6] = z.y, r.m[10] = z.z;
    return r;
}

} // namespace core
