// BODYCAM ULTRA — ядро собственного движка: математика, память, задачи, время, лог.
#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cassert>
#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <functional>
#include <chrono>
#include <memory>
#include <limits>
#include <map>
#include <string_view>

#define BV_PI 3.14159265358979f
#define BV_DEG (BV_PI / 180.f)
#define BV_ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define BV_ALIGNED(x) alignas(x)

namespace bv {

inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
inline uint32_t fnv1a(const void* p, size_t n, uint32_t h = 2166136261u) {
    auto b = (const uint8_t*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } return h; }
inline uint32_t fnv1a(std::string_view s) { return fnv1a(s.data(), s.size()); }
inline float rad(float d) { return d * BV_DEG; }

// ---------------------------------------------------------------- vec / mat / quat
struct Vec2 {
    float x = 0, y = 0; Vec2() {} Vec2(float a, float b) : x(a), y(b) {} Vec2(float a) : x(a), y(a) {}
    Vec2 operator+(const Vec2& o) const { return { x + o.x, y + o.y }; }
    Vec2 operator-(const Vec2& o) const { return { x - o.x, y - o.y }; }
    Vec2 operator*(float s) const { return { x * s, y * s }; }
    Vec2 operator/(float s) const { return { x / s, y / s }; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    float lengthSq() const { return x * x + y * y; }
    float length() const { return sqrtf(x * x + y * y); }
};
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() {} Vec3(float a) : x(a), y(a), z(a) {} Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vec3 operator+(const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator-() const { return { -x, -y, -z }; }
    Vec3 operator*(float s) const { return { x * s, y * s, z * s }; }
    Vec3 operator/(float s) const { float inv = 1.f / s; return { x * inv, y * inv, z * inv }; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    Vec3& operator/=(float s) { float i = 1.f / s; x *= i; y *= i; z *= i; return *this; }
    float operator[](int i) const { return (&x)[i]; } float& operator[](int i) { return (&x)[i]; }
};
inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float lengthSq(const Vec3& v) { return dot(v, v); }
inline float lengthSq(const Vec2& v) { return v.lengthSq(); }
inline float length(const Vec2& v) { return v.length(); }
inline float length(const Vec3& v) { return sqrtf(lengthSq(v)); }
inline Vec3 normalize(const Vec3& v) { float l = length(v); return l > 1e-20f ? v / l : Vec3(0, 0, 1); }
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 minv(const Vec3& a, const Vec3& b) { return { a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z }; }
inline Vec3 maxv(const Vec3& a, const Vec3& b) { return { a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z }; }
inline Vec3 absv(const Vec3& a) { return { fabsf(a.x), fabsf(a.y), fabsf(a.z) }; }
inline Vec3 clampv(const Vec3& a, const Vec3& lo, const Vec3& hi) { return minv(hi, maxv(lo, a)); }
inline Vec3 reflect(const Vec3& v, const Vec3& n) { return v - n * (2.f * dot(v, n)); }
inline float signf(float x) { return x < 0 ? -1.f : 1.f; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() {} Vec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    Vec3 xyz() const { return { x, y, z }; }
    Vec4 operator+(const Vec4& o) const { return { x + o.x, y + o.y, z + o.z, w + o.w }; }
    Vec4 operator-(const Vec4& o) const { return { x - o.x, y - o.y, z - o.z, w - o.w }; }
    Vec4 operator*(float s) const { return { x * s, y * s, z * s, w * s }; }
    Vec4 operator*(const Vec4& o) const { return { x * o.x, y * o.y, z * o.z, w * o.w }; }
    Vec4& operator+=(const Vec4& o) { x += o.x; y += o.y; z += o.z; w += o.w; return *this; }
};

struct IVec3 { int x = 0, y = 0, z = 0; IVec3() {} IVec3(int a, int b, int c) : x(a), y(b), z(c) {} bool operator==(const IVec3& o) const { return x == o.x && y == o.y && z == o.z; } };

//column-major, правая система, Y вверх, камера смотрит вдоль -Z
struct Mat4 {
    float m[16];
    Mat4() { for (int i = 0; i < 16; i++) m[i] = 0; m[0] = m[5] = m[10] = m[15] = 1; }
    static Mat4 identity() { Mat4 r; return r; }
    static Mat4 zero() { Mat4 r; for (int i = 0; i < 16; i++) r.m[i] = 0; return r; }
    static Mat4 translation(const Vec3& t) { Mat4 r = identity(); r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
    static Mat4 scaling(const Vec3& s) { Mat4 r = identity(); r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
    static Mat4 rotationX(float a) { Mat4 r = identity(); float c = cosf(a), s = sinf(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
    static Mat4 rotationY(float a) { Mat4 r = identity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
    static Mat4 rotationZ(float a) { Mat4 r = identity(); float c = cosf(a), s = sinf(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
    static Mat4 rotationAxis(const Vec3& ax, float a) { Vec3 n = normalize(ax); float c = cosf(a), s = sinf(a), t = 1 - c; Mat4 r = identity();
        r.m[0] = t * n.x * n.x + c; r.m[1] = t * n.x * n.y + s * n.z; r.m[2] = t * n.x * n.z - s * n.y;
        r.m[4] = t * n.x * n.y - s * n.z; r.m[5] = t * n.y * n.y + c; r.m[6] = t * n.y * n.z + s * n.x;
        r.m[8] = t * n.x * n.z + s * n.y; r.m[9] = t * n.y * n.z - s * n.x; r.m[10] = t * n.z * n.z + c; return r; }
    static Mat4 fromQuat(const struct Quat& q);
    static Mat4 perspective(float fovy, float aspect, float zn, float zf, bool reverse = false) {
        Mat4 r = identity(); for (int i = 0; i < 16; i++) r.m[i] = 0; float f = 1.f / tanf(fovy * .5f);
        r.m[0] = f / aspect; r.m[5] = f;
        if (!reverse) { r.m[10] = zf / (zn - zf); r.m[11] = -1; r.m[14] = zn * zf / (zn - zf); }
        else { r.m[10] = zn / (zf - zn); r.m[11] = -1; r.m[14] = zn * zf / (zf - zn); }  // обратная глубина: 0 = далеко
        return r; }
    static Mat4 ortho(float l, float r_, float b, float t, float n, float f) { Mat4 r = identity(); for (int i = 0; i < 16; i++) r.m[i] = 0;
        r.m[0] = 2 / (r_ - l); r.m[5] = 2 / (t - b); r.m[10] = 1 / (f - n); r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -n / (f - n); r.m[15] = 1; return r; }
    Mat4 operator*(const Mat4& o) const { Mat4 r; for (int c = 0; c < 4; c++) for (int rw = 0; rw < 4; rw++) { float s = 0; for (int k = 0; k < 4; k++) s += m[k * 4 + rw] * o.m[c * 4 + k]; r.m[c * 4 + rw] = s; } return r; }
    Vec4 operator*(const Vec4& v) const { return { m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w, m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w, m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w }; }
    Vec3 transformPoint(const Vec3& p) const { Vec4 r = (*this) * Vec4(p, 1); return r.w != 0 ? Vec3(r.x / r.w, r.y / r.w, r.z / r.w) : r.xyz(); }
    Vec3 transformDir(const Vec3& p) const { return { m[0] * p.x + m[4] * p.y + m[8] * p.z, m[1] * p.x + m[5] * p.y + m[9] * p.z, m[2] * p.x + m[6] * p.y + m[10] * p.z }; }
    Vec3 translation() const { return { m[12], m[13], m[14] }; }
    Vec3 right() const { return { m[0], m[1], m[2] }; }
    Vec3 up() const { return { m[4], m[5], m[6] }; }
    Vec3 fwd() const { return { -m[8], -m[9], -m[10] }; }
    bool operator==(const Mat4& o) const { return memcmp(m, o.m, sizeof m) == 0; }
    bool operator!=(const Mat4& o) const { return !(*this == o); }
    Mat4 transposed() const { Mat4 r; for (int c = 0; c < 4; c++) for (int rw = 0; rw < 4; rw++) r.m[c * 4 + rw] = m[rw * 4 + c]; return r; }
    Mat4 inverse() const {
        float a00 = m[0], a01 = m[1], a02 = m[2], a03 = m[3], a10 = m[4], a11 = m[5], a12 = m[6], a13 = m[7], a20 = m[8], a21 = m[9], a22 = m[10], a23 = m[11], a30 = m[12], a31 = m[13], a32 = m[14], a33 = m[15];
        float b00 = a00 * a11 - a01 * a10, b01 = a00 * a12 - a02 * a10, b02 = a00 * a13 - a03 * a10, b03 = a01 * a12 - a02 * a11, b04 = a01 * a13 - a03 * a11, b05 = a02 * a13 - a03 * a12;
        float b06 = a20 * a31 - a21 * a30, b07 = a20 * a32 - a22 * a30, b08 = a20 * a33 - a23 * a30, b09 = a21 * a32 - a22 * a31, b10 = a21 * a33 - a23 * a31, b11 = a22 * a33 - a23 * a32;
        float det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06; if (fabsf(det) < 1e-30f) return identity(); det = 1.f / det;
        Mat4 r; r.m[0] = (a11 * b11 - a12 * b10 + a13 * b09) * det; r.m[1] = (a02 * b10 - a01 * b11 - a03 * b09) * det; r.m[2] = (a31 * b05 - a32 * b04 + a33 * b03) * det; r.m[3] = (a22 * b04 - a21 * b05 - a23 * b03) * det;
        r.m[4] = (a12 * b08 - a10 * b11 - a13 * b07) * det; r.m[5] = (a00 * b11 - a02 * b08 + a03 * b07) * det; r.m[6] = (a32 * b02 - a30 * b05 - a33 * b01) * det; r.m[7] = (a20 * b05 - a22 * b02 + a23 * b01) * det;
        r.m[8] = (a10 * b10 - a11 * b08 + a13 * b06) * det; r.m[9] = (a01 * b08 - a00 * b10 - a03 * b06) * det; r.m[10] = (a30 * b04 - a31 * b02 + a33 * b00) * det; r.m[11] = (a21 * b02 - a20 * b04 - a23 * b00) * det;
        r.m[12] = (a11 * b07 - a10 * b09 - a12 * b06) * det; r.m[13] = (a00 * b09 - a01 * b07 + a02 * b06) * det; r.m[14] = (a31 * b01 - a30 * b03 - a32 * b00) * det; r.m[15] = (a20 * b03 - a21 * b01 + a22 * b00) * det;
        return r; }
};
inline Mat4 compose(const Vec3& t, const struct Quat& r, const Vec3& s);

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
    Quat() {} Quat(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    static Quat axisAngle(const Vec3& ax, float a) { Vec3 n = normalize(ax); float s = sinf(a * .5f); return Quat(n.x * s, n.y * s, n.z * s, cosf(a * .5f)); }
    static Quat euler(float pitch, float yaw, float roll) { return axisAngle({ 0, 1, 0 }, yaw) * axisAngle({ 1, 0, 0 }, pitch) * axisAngle({ 0, 0, 1 }, roll); }
    static Quat fromTo(const Vec3& a, const Vec3& b) { float d = bv::dot(a, b); if (d > .99999f) return Quat(); if (d < -.99999f) { Vec3 ax = cross(a, Vec3(1, 0, 0)); if (lengthSq(ax) < 1e-6f) ax = cross(a, Vec3(0, 1, 0)); return axisAngle(ax, BV_PI); }
        Vec3 c = cross(a, b); Quat q(c.x, c.y, c.z, 1 + d); float il = 1.f / sqrtf(1 + 2 * d + d * d + c.x * c.x + c.y * c.y + c.z * c.z); return Quat(q.x * il, q.y * il, q.z * il, q.w * il); }
    static Quat fromBasis(const Vec3& x, const Vec3& y, const Vec3& z) { Mat4 m = Mat4::identity(); m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z; m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z; m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z; return fromMatrix(m); }
    static Quat fromMatrix(const Mat4& m) {
        float tr = m.m[0] + m.m[5] + m.m[10]; Quat q;
        if (tr > 0) { float s = sqrtf(tr + 1) * 2; q.w = s * .25f; q.x = (m.m[6] - m.m[9]) / s; q.y = (m.m[8] - m.m[2]) / s; q.z = (m.m[1] - m.m[4]) / s; }
        else if (m.m[0] > m.m[5] && m.m[0] > m.m[10]) { float s = sqrtf(1 + m.m[0] - m.m[5] - m.m[10]) * 2; q.w = (m.m[6] - m.m[9]) / s; q.x = s * .25f; q.y = (m.m[4] + m.m[1]) / s; q.z = (m.m[8] + m.m[2]) / s; }
        else if (m.m[5] > m.m[10]) { float s = sqrtf(1 + m.m[5] - m.m[0] - m.m[10]) * 2; q.w = (m.m[8] - m.m[2]) / s; q.x = (m.m[4] + m.m[1]) / s; q.y = s * .25f; q.z = (m.m[9] + m.m[6]) / s; }
        else { float s = sqrtf(1 + m.m[10] - m.m[0] - m.m[5]) * 2; q.w = (m.m[1] - m.m[4]) / s; q.x = (m.m[8] + m.m[2]) / s; q.y = (m.m[9] + m.m[6]) / s; q.z = s * .25f; }
        return normalized(q); }
    Quat operator*(const Quat& o) const { return Quat(w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w, w * o.w - x * o.x - y * o.y - z * o.z); }
    Quat conjugate() const { return Quat(-x, -y, -z, w); }
    Quat inverse() const { return normalized(conjugate()); }
    Vec3 rotate(const Vec3& v) const { Vec3 u(x, y, z); return v + 2.f * cross(u, cross(u, v) + w * v); }
    Vec3 operator*(const Vec3& v) const { return rotate(v); }
    static Quat normalized(const Quat& q) { float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return l > 1e-20f ? Quat(q.x / l, q.y / l, q.z / l, q.w / l) : Quat(); }
    Quat negate() const { return Quat(-x, -y, -z, -w); }
    float dot(const Quat& o) const { return x * o.x + y * o.y + z * o.z + w * o.w; }
    static Quat slerp(const Quat& a, const Quat& b, float t) { float d = a.dot(b); Quat bb = d < 0 ? b.negate() : b; d = fabsf(d); if (d > .9995f) return normalized(lerpq(a, bb, t));
        float th = acosf(d); return lerpq(a, bb, sinf(t * th) / sinf(th)); }
    static Quat lerpq(const Quat& a, const Quat& b, float t) { return normalized(Quat(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t)); }
};
inline Mat4 Mat4::fromQuat(const Quat& q) { Mat4 r = identity(); float x = q.x, y = q.y, z = q.z, w = q.w;
    r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + w * z); r.m[2] = 2 * (x * z - w * y);
    r.m[4] = 2 * (x * y - w * z); r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + w * x);
    r.m[8] = 2 * (x * z + w * y); r.m[9] = 2 * (y * z - w * x); r.m[10] = 1 - 2 * (x * x + y * y); return r; }
inline Mat4 compose(const Vec3& t, const Quat& r, const Vec3& s) { Mat4 m = Mat4::fromQuat(r); m.m[0] *= s.x; m.m[1] *= s.x; m.m[2] *= s.x; m.m[4] *= s.y; m.m[5] *= s.y; m.m[6] *= s.y; m.m[8] *= s.z; m.m[9] *= s.z; m.m[10] *= s.z; m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z; return m; }

// критически демпфированная пружина (для камеры, оружия, анимаций)
struct Spring { float x = 0, v = 0; void step(float target, float stiffness, float damping, float dt) {
    float h = dt > .033f ? .033f : dt; int n = dt > .033f ? (int)(dt / .033f) + 1 : 1; h = dt / n; for (int i = 0; i < n; i++) { v += (stiffness * (target - x) - damping * v) * h; x += v * h; } } };

// ---------------------------------------------------------------- AABB / плоскости / лучи
struct AABB {
    Vec3 mn{ 1e30f, 1e30f, 1e30f }, mx{ -1e30f, -1e30f, -1e30f };
    AABB() {} AABB(const Vec3& a, const Vec3& b) : mn(a), mx(b) {}
    Vec3 center() const { return (mn + mx) * .5f; }
    Vec3 size() const { return mx - mn; }
    float radius() const { return length(size()) * .5f; }
    void expand(const Vec3& p) { mn = minv(mn, p); mx = maxv(mx, p); }
    void expand(const AABB& b) { expand(b.mn); expand(b.mx); }
    bool valid() const { return mn.x <= mx.x; }
    bool contains(const Vec3& p) const { return p.x >= mn.x && p.y >= mn.y && p.z >= mn.z && p.x <= mx.x && p.y <= mx.y && p.z <= mx.z; }
    AABB transformed(const Mat4& m) const { AABB r; Vec3 c = m.transformPoint(center()), e = absv(m.transformDir(size() * .5f)); r.mn = c - e; r.mx = c + e; return r; }
};
// slab-тест; возвращает t входа (0..1) или -1
inline float rayAABB(const Vec3& o, const Vec3& d, const AABB& b, float tmax, float* tExit = nullptr) {
    float t0 = 0, t1 = tmax; bool inside = true;
    for (int i = 0; i < 3; i++) {
        if (fabsf(d[i]) < 1e-9f) { if (o[i] < b.mn[i] || o[i] > b.mx[i]) return -1; continue; }
        float inv = 1.f / d[i]; float ta = (b.mn[i] - o[i]) * inv, tb = (b.mx[i] - o[i]) * inv; if (ta > tb) std::swap(ta, tb);
        if (ta > t0) { t0 = ta; inside = false; } if (tb < t1) t1 = tb; if (t0 > t1) return -1;
    }
    if (tExit) *tExit = t1;
    if (inside) return 0.f;
    return t0;
}
// треугольник (Мёллер-Трумор), barycentric
inline float rayTri(const Vec3& o, const Vec3& d, const Vec3& a, const Vec3& b, const Vec3& c, float tmax, Vec3* n = nullptr) {
    Vec3 e1 = b - a, e2 = c - a, p = cross(d, e2); float det = dot(e1, p); if (fabsf(det) < 1e-9f) return -1;
    float inv = 1 / det; Vec3 tv = o - a; float u = dot(tv, p) * inv; if (u < 0 || u > 1) return -1;
    Vec3 qv = cross(tv, e1); float v = dot(d, qv) * inv; if (v < 0 || u + v > 1) return -1;
    float t = dot(e2, qv) * inv; if (t < 0 || t > tmax) return -1; if (n) *n = normalize(cross(e1, e2)); return t;
}
inline bool raySphere(const Vec3& o, const Vec3& d, const Vec3& c, float r, float tmax, float* tOut) {
    Vec3 m = o - c; float b = dot(m, d), cc = dot(m, m) - r * r; if (cc > 0 && b > 0) return false; float disc = b * b - cc; if (disc < 0) return false;
    float t = -b - sqrtf(disc); if (t < 0) t = 0; if (t > tmax) return false; *tOut = t; return true; }

struct Frustum {
    Vec4 p[6];
    static Frustum fromMatrix(const Mat4& m) { Frustum f; auto row = [&](int r) { return Vec4(m.m[r], m.m[4 + r], m.m[8 + r], m.m[12 + r]); };
        Vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3); f.p[0] = r3 + r0; f.p[1] = r3 - r0; f.p[2] = r3 + r1; f.p[3] = r3 - r1; f.p[4] = r3 + r2; f.p[5] = r3 - r2; return f; }
    bool intersectsSphere(const Vec3& c, float r) const { for (int i = 0; i < 6; i++) { const Vec4& q = p[i]; if (q.x * c.x + q.y * c.y + q.z * c.z + q.w < -r * sqrtf(q.x * q.x + q.y * q.y + q.z * q.z)) return false; } return true; }
    bool intersectsAABB(const AABB& b) const { Vec3 c = b.center(), e = b.size() * .5f; for (int i = 0; i < 6; i++) { const Vec4& q = p[i]; if (q.x * c.x + q.y * c.y + q.z * c.z + q.w < -(fabsf(q.x * e.x) + fabsf(q.y * e.y) + fabsf(q.z * e.z))) return false; } return true; }
};

// ---------------------------------------------------------------- ГПСЧ и шум
struct Rng { uint32_t s; explicit Rng(uint32_t seed = 1) : s(seed ? seed : 1) {} uint32_t u32() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } float f() { return (u32() & 0xFFFFFF) / 16777216.f; } float range(float a, float b) { return a + (b - a) * f(); } int range(int a, int b) { return a + (int)(u32() % (uint32_t)(b - a + 1)); } };
inline float fractf(float x) { return x - floorf(x); }
float hash11(float p); float noise1(float x); float noise3(const Vec3& p); float fbm3(const Vec3& p, int oct);
struct Vec3Hash { size_t operator()(const IVec3& v) const { return (uint64_t)v.x * 73856093ULL ^ (uint64_t)v.y * 19349663ULL ^ (uint64_t)v.z * 83492791ULL; } };

// ---------------------------------------------------------------- память
// арена: линейное выделение, освобождение блоками
struct Arena {
    uint8_t* base = nullptr; size_t cap = 0, off = 0; std::vector<void*> chunks;
    explicit Arena(size_t first = 1 << 20) { grow(first); }
    ~Arena() { for (void* c : chunks) free(c); }
    void grow(size_t n) { size_t sz = cap ? cap * 2 : (1 << 20); while (sz < n) sz *= 2; uint8_t* c = (uint8_t*)malloc(sz); if (!c) { fprintf(stderr, "arena: out of memory\n"); abort(); } chunks.push_back(c); base = c; cap = sz; off = 0; }
    void* alloc(size_t n, size_t align = 16) { size_t a = (align - 1); size_t p = (off + a) & ~a; if (p + n > cap) { grow(n + 64); p = 0; } void* r = base + p; off = p + n; return r; }
    template<class T> T* make(size_t count = 1) { return (T*)alloc(sizeof(T) * count, alignof(T)); }
    template<class T, class... A> T* create(A&&... a) { return new (alloc(sizeof(T), alignof(T))) T(std::forward<A>(a)...); }
    void reset() { off = 0; }
    Arena(const Arena&) = delete; Arena& operator=(const Arena&) = delete;
};
// кадровый аллокатор (сбрасывается каждый кадр)
extern Arena* g_frameArena;

// пул свободных блоков для GPU-буферов (стриминг мешей и текстур)
struct FreeList {
    struct Node { size_t off, size; int next; };
    std::vector<Node> nodes; int head = -1; int freeNodes = -1; size_t total = 0, used = 0;
    void init(size_t size) { nodes.clear(); freeNodes = -1; head = -1; total = size; used = 0; free(0, size); }
    void free(size_t off, size_t size) { int id; if (freeNodes >= 0) { id = freeNodes; freeNodes = nodes[id].next; } else { id = (int)nodes.size(); nodes.emplace_back(); }
        nodes[id] = { off, size, head }; head = id; }
    size_t alloc(size_t size, size_t align = 256) {
        int* link = &head; while (*link >= 0) { Node& n = nodes[*link]; size_t start = (n.off + align - 1) & ~(align - 1); if (start + size <= n.off + n.size) {
            size_t rest = n.off + n.size - (start + size); int id = *link; (void)id; *link = n.next; used += size; if (rest > 0) free(start + size, rest); return start; } link = &n.next; }
        return SIZE_MAX; }
    void coalesce() { std::sort(nodes.begin(), nodes.end(), [](const Node& a, const Node& b) { return a.off < b.off; }); freeNodes = -1; head = -1; size_t i = 0;
        while (i < nodes.size()) { size_t o = nodes[i].off, e = o + nodes[i].size; size_t j = i + 1; while (j < nodes.size() && nodes[j].off == e) { e += nodes[j].size; j++; } free(o, e - o); i = j; } }
};

// ---------------------------------------------------------------- журнал
enum class LogLevel { Debug, Info, Warn, Error };
void logMsg(LogLevel l, const char* fmt, ...);
#define LOGI(...) bv::logMsg(bv::LogLevel::Info, __VA_ARGS__)
#define LOGW(...) bv::logMsg(bv::LogLevel::Warn, __VA_ARGS__)
#define LOGE(...) bv::logMsg(bv::LogLevel::Error, __VA_ARGS__)
extern std::string g_appDir;
std::string loadFile(const std::string& path, bool* ok = nullptr);
bool saveFile(const std::string& path, const void* data, size_t size);
std::string appDir();

// ---------------------------------------------------------------- время
double timeNow();
inline float easeInOut(float t) { return t * t * (3 - 2 * t); }
inline float easeOut(float t) { return 1 - (1 - t) * (1 - t); }

// ---------------------------------------------------------------- система задач
struct JobSystem {
    struct Job { std::function<void()> fn; };
    std::vector<Job> queue; std::mutex mu; std::condition_variable cv, doneCv; int pending = 0; std::vector<std::thread> workers; bool stop = false; int remaining = 0;
    void start(int threads) { for (int i = 0; i < threads; i++) workers.emplace_back([this] { worker(); }); }
    void worker() { while (true) { Job j; { std::unique_lock<std::mutex> l(mu); cv.wait(l, [this] { return stop || !queue.empty(); }); if (stop && queue.empty()) return; j = std::move(queue.back()); queue.pop_back(); }
        j.fn(); { std::unique_lock<std::mutex> l(mu); remaining--; if (remaining == 0) doneCv.notify_all(); } } }
    void submit(std::function<void()> f) { { std::unique_lock<std::mutex> l(mu); queue.emplace_back(Job{ std::move(f) }); remaining++; } cv.notify_one(); }
    void wait() { std::unique_lock<std::mutex> l(mu); doneCv.wait(l, [this] { return remaining == 0; }); }
    void shutdown() { { std::unique_lock<std::mutex> l(mu); stop = true; } cv.notify_all(); for (auto& t : workers) if (t.joinable()) t.join(); workers.clear(); }
};
extern JobSystem g_jobs;
// параллельный for по диапазону
void parallelFor(int count, int grain, const std::function<void(int, int)>& body);

}  // namespace bv
