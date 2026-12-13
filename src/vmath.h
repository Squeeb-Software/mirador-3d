// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - small vector math library
#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

constexpr float PI = 3.14159265358979f;
constexpr float INF = 1e30f;

inline float rad(float d) { return d * PI / 180.f; }
inline float deg(float r) { return r * 180.f / PI; }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float sat(float v) { return clampf(v, 0.f, 1.f); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float e0, float e1, float x) {
    float t = sat((x - e0) / (e1 - e0));
    return t * t * (3.f - 2.f * t);
}
inline float fractf(float x) { return x - std::floor(x); }

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() = default;
    constexpr V3(float a, float b, float c) : x(a), y(b), z(c) {}
    explicit constexpr V3(float a) : x(a), y(a), z(a) {}
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(const V3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    V3 operator/(const V3& o) const { return {x / o.x, y / o.y, z / o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    V3 operator/(float s) const { float i = 1.f / s; return {x * i, y * i, z * i}; }
    V3 operator-() const { return {-x, -y, -z}; }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    V3& operator*=(const V3& o) { x *= o.x; y *= o.y; z *= o.z; return *this; }
    V3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float operator[](int i) const { return (&x)[i]; }
    float& operator[](int i) { return (&x)[i]; }
};
inline V3 operator*(float s, const V3& v) { return v * s; }
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float len(const V3& v) { return std::sqrt(dot(v, v)); }
inline V3 norm(const V3& v) {
    float l = len(v);
    return l > 1e-20f ? v / l : V3(0, 1, 0);
}
inline V3 mix(const V3& a, const V3& b, float t) { return a + (b - a) * t; }
inline V3 vmin(const V3& a, const V3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline V3 vmax(const V3& a, const V3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline V3 vclamp(const V3& v, float a, float b) { return {clampf(v.x, a, b), clampf(v.y, a, b), clampf(v.z, a, b)}; }
inline float luma(const V3& c) { return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z; }
inline V3 reflect(const V3& d, const V3& n) { return d - n * (2.f * dot(d, n)); }
inline bool refract(const V3& d, const V3& n, float eta, V3& out) {
    float ci = -dot(d, n);
    float k = 1.f - eta * eta * (1.f - ci * ci);
    if (k < 0) return false;
    out = d * eta + n * (eta * ci - std::sqrt(k));
    return true;
}

struct M3 {
    float m[3][3];
    static M3 ident() { M3 r{}; r.m[0][0] = r.m[1][1] = r.m[2][2] = 1; return r; }
    static M3 diag(const V3& s) { M3 r{}; r.m[0][0] = s.x; r.m[1][1] = s.y; r.m[2][2] = s.z; return r; }
    V3 operator*(const V3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
                m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    M3 operator*(const M3& o) const {
        M3 r{};
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++)
                r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
        return r;
    }
    M3 T() const {
        M3 r{};
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) r.m[i][j] = m[j][i];
        return r;
    }
};
inline M3 rotX(float d) {
    float c = std::cos(rad(d)), s = std::sin(rad(d));
    M3 r = M3::ident(); r.m[1][1] = c; r.m[1][2] = -s; r.m[2][1] = s; r.m[2][2] = c; return r;
}
inline M3 rotY(float d) {
    float c = std::cos(rad(d)), s = std::sin(rad(d));
    M3 r = M3::ident(); r.m[0][0] = c; r.m[0][2] = s; r.m[2][0] = -s; r.m[2][2] = c; return r;
}
inline M3 rotZ(float d) {
    float c = std::cos(rad(d)), s = std::sin(rad(d));
    M3 r = M3::ident(); r.m[0][0] = c; r.m[0][1] = -s; r.m[1][0] = s; r.m[1][1] = c; return r;
}
inline M3 eulerRot(const V3& d) { return rotY(d.y) * rotX(d.x) * rotZ(d.z); }
inline M3 axisRot(int axis, float d) { return axis == 0 ? rotX(d) : axis == 1 ? rotY(d) : rotZ(d); }
// Inverse of eulerRot: degrees (x, y, z) with R = Ry(y) * Rx(x) * Rz(z)
inline V3 matToEuler(const M3& R) {
    auto deg = [](float r) { return r * 57.29577951f; };
    float sx = -R.m[1][2];
    sx = sx < -1.f ? -1.f : (sx > 1.f ? 1.f : sx);
    float x = std::asin(sx), y, z;
    if (std::fabs(sx) < 0.99999f) {
        y = std::atan2(R.m[0][2], R.m[2][2]);
        z = std::atan2(R.m[1][0], R.m[1][1]);
    } else {  // gimbal lock: fold all of the remaining turn into y
        y = std::atan2(-R.m[2][0], R.m[0][0]);
        z = 0;
    }
    auto tidy = [](float d) {  // remove float noise such as 44.99998
        float r = std::round(d * 1000.f) / 1000.f;
        return r == 0.f ? 0.f : r;
    };
    return {tidy(deg(x)), tidy(deg(y)), tidy(deg(z))};
}

// Object <-> world transform: world = R*S*p + t
struct Xform {
    M3 M = M3::ident(), Mi = M3::ident(), N = M3::ident();
    V3 t;
    void set(const V3& pos, const V3& rotDeg, V3 s) {
        auto fix = [](float v) { return std::fabs(v) < 1e-3f ? (v < 0 ? -1e-3f : 1e-3f) : v; };
        s = {fix(s.x), fix(s.y), fix(s.z)};
        M3 R = eulerRot(rotDeg);
        M = R * M3::diag(s);
        V3 is(1.f / s.x, 1.f / s.y, 1.f / s.z);
        Mi = M3::diag(is) * R.T();
        N = R * M3::diag(is);
        t = pos;
    }
    V3 toWorld(const V3& p) const { return M * p + t; }
    V3 toObj(const V3& p) const { return Mi * (p - t); }
    V3 dirToObj(const V3& d) const { return Mi * d; }
    V3 nToWorld(const V3& n) const { return norm(N * n); }
};

struct Ray {
    V3 o, d;
};

inline bool rayBox(const V3& o, const V3& d, const V3& lo, const V3& hi, float& t0, float& t1) {
    for (int a = 0; a < 3; a++) {
        if (std::fabs(d[a]) < 1e-12f) {
            if (o[a] < lo[a] || o[a] > hi[a]) return false;
            continue;
        }
        float inv = 1.f / d[a];
        float ta = (lo[a] - o[a]) * inv, tb = (hi[a] - o[a]) * inv;
        if (ta > tb) std::swap(ta, tb);
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return false;
    }
    return true;
}

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed * 6364136223846793005ULL + 1442695040888963407ULL) { nextu(); }
    uint32_t nextu() {
        uint64_t old = s;
        s = old * 6364136223846793005ULL + 1442695040888963407ULL;
        uint32_t xs = (uint32_t)(((old >> 18u) ^ old) >> 27u);
        uint32_t rot = (uint32_t)(old >> 59u);
        return (xs >> rot) | (xs << ((32 - rot) & 31));
    }
    float next() { return (nextu() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * next(); }
};

inline uint32_t hashu(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hash3i(int x, int y, int z) {
    uint32_t h = hashu((uint32_t)x * 73856093u ^ hashu((uint32_t)y * 19349663u ^ hashu((uint32_t)z * 83492791u)));
    return (h & 0xFFFFFF) / 16777216.f;
}
