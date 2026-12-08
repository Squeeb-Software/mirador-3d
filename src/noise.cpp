// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - gradient noise (improved Perlin style, own permutation)
#include "noise.h"

namespace {
struct Perm {
    int p[512];
    Perm() {
        int t[256];
        for (int i = 0; i < 256; i++) t[i] = i;
        uint32_t s = 0x9E3779B9u;
        for (int i = 255; i > 0; i--) {
            s = s * 1664525u + 1013904223u;
            int j = (int)((s >> 8) % (uint32_t)(i + 1));
            std::swap(t[i], t[j]);
        }
        for (int i = 0; i < 512; i++) p[i] = t[i & 255];
    }
};
const Perm g_perm;

inline float fade(float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); }
inline float grad(int h, float x, float y, float z) {
    int hh = h & 15;
    float u = hh < 8 ? x : y;
    float v = hh < 4 ? y : (hh == 12 || hh == 14 ? x : z);
    return ((hh & 1) ? -u : u) + ((hh & 2) ? -v : v);
}
}  // namespace

float perlin(float x, float y, float z) {
    const int* P = g_perm.p;
    float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    int X = (int)fx & 255, Y = (int)fy & 255, Z = (int)fz & 255;
    x -= fx; y -= fy; z -= fz;
    float u = fade(x), v = fade(y), w = fade(z);
    int A = P[X] + Y, AA = P[A] + Z, AB = P[A + 1] + Z;
    int B = P[X + 1] + Y, BA = P[B] + Z, BB = P[B + 1] + Z;
    float r = mixf(mixf(mixf(grad(P[AA], x, y, z), grad(P[BA], x - 1, y, z), u),
                        mixf(grad(P[AB], x, y - 1, z), grad(P[BB], x - 1, y - 1, z), u), v),
                   mixf(mixf(grad(P[AA + 1], x, y, z - 1), grad(P[BA + 1], x - 1, y, z - 1), u),
                        mixf(grad(P[AB + 1], x, y - 1, z - 1), grad(P[BB + 1], x - 1, y - 1, z - 1), u), v),
                   w);
    return r;
}

float fbm(const V3& p, int oct, float lac, float gain) {
    float sum = 0, amp = 1, norm = 0;
    V3 q = p;
    for (int i = 0; i < oct; i++) {
        sum += perlin(q) * amp;
        norm += amp;
        amp *= gain;
        q = q * lac + V3(17.3f, 3.1f, 9.7f);
    }
    return sum / norm * 1.6f;
}

float turbulence(const V3& p, int oct) {
    float sum = 0, amp = 1, norm = 0;
    V3 q = p;
    for (int i = 0; i < oct; i++) {
        sum += std::fabs(perlin(q)) * amp;
        norm += amp;
        amp *= 0.5f;
        q = q * 2.f + V3(5.2f, 1.3f, 7.1f);
    }
    return sum / norm * 1.6f;
}

float ridged(const V3& p, int oct) {
    float sum = 0, amp = 0.5f, w = 1.f, norm = 0;
    V3 q = p;
    for (int i = 0; i < oct; i++) {
        float n = 1.f - std::fabs(perlin(q) * 1.4f);
        n = n * n * w;
        w = clampf(n * 2.f, 0.f, 1.f);
        sum += n * amp;
        norm += amp;
        amp *= 0.5f;
        q = q * 2.03f + V3(3.7f, 8.1f, 2.9f);
    }
    return sum / norm;
}
