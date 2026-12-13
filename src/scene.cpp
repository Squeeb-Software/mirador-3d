// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - scene, presets, terrain generators, file I/O
#include "scene.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include "noise.h"

const char* objTypeName(int t) {
    static const char* n[] = {"Water", "Cloud Plane", "Ground", "Terrain", "Stone", "Sphere", "Cube",
                              "Cylinder", "Cone", "Pyramid", "Torus", "Disc", "Light"};
    return (t >= 0 && t < OT_COUNT) ? n[t] : "?";
}
const char* texTypeName(int t) {
    static const char* n[] = {"Solid", "Strata", "Marble", "Granite", "Altitude",
                              "Wood", "Checker", "Mottled", "Lava", "Waves", "Image"};
    return (t >= 0 && t < TX_COUNT) ? n[t] : "?";
}
const char* texMapName(int m) {
    static const char* n[] = {"Auto", "Box", "Top", "Ball", "Tube"};
    return (m >= 0 && m < TM_COUNT) ? n[m] : "?";
}

V3 TexImage::sample(float u, float v) const {
    if (w <= 0 || h <= 0 || !std::isfinite(u) || !std::isfinite(v)) return V3(1, 0, 1);
    double x = (double)u * w - 0.5, y = (double)v * h - 0.5;
    double fx = std::floor(x), fy = std::floor(y);
    float tx = (float)(x - fx), ty = (float)(y - fy);
    auto wrap = [](double i, int n) {
        long long k = (long long)std::fmod(i, (double)n);
        return (int)(k < 0 ? k + n : k);
    };
    int x0 = wrap(fx, w), x1 = (x0 + 1) % w, y0 = wrap(fy, h), y1 = (y0 + 1) % h;
    auto at = [&](int xx, int yy) {
        uint32_t p = px[(size_t)yy * w + xx];
        return V3((float)((p >> 16) & 255), (float)((p >> 8) & 255), (float)(p & 255)) * (1.f / 255.f);
    };
    return mix(mix(at(x0, y0), at(x1, y0), tx), mix(at(x0, y1), at(x1, y1), tx), ty);
}

// ------------------------------------------------------------------ presets
static Material M(const char* name, V3 c1, V3 c2, V3 c3, int tex, float scale) {
    Material m;
    m.name = name; m.c1 = c1; m.c2 = c2; m.c3 = c3; m.tex = tex; m.texScale = scale;
    return m;
}

const std::vector<Material>& materialPresets() {
    static std::vector<Material> v = [] {
        std::vector<Material> r;
        Material m;
        m = M("Chrome", {0.86f, 0.88f, 0.92f}, {0.5f, 0.5f, 0.5f}, {1, 1, 1}, TX_SOLID, 1);
        m.diffuse = 0.12f; m.ambient = 0.1f; m.specular = 1.f; m.shininess = 150; m.metallic = 1; m.reflect = 0.88f;
        r.push_back(m);
        m = M("Gold Leaf", {1.f, 0.76f, 0.33f}, {0.6f, 0.4f, 0.1f}, {1, 1, 1}, TX_SOLID, 1);
        m.diffuse = 0.3f; m.ambient = 0.2f; m.specular = 0.9f; m.shininess = 90; m.metallic = 1; m.reflect = 0.65f;
        r.push_back(m);
        m = M("Glass", {0.86f, 0.96f, 0.95f}, {1, 1, 1}, {1, 1, 1}, TX_SOLID, 1);
        m.diffuse = 0.05f; m.ambient = 0.05f; m.specular = 1.f; m.shininess = 250; m.reflect = 0.06f; m.transp = 0.92f; m.ior = 1.5f;
        r.push_back(m);
        m = M("Ocean Water", {0.03f, 0.16f, 0.22f}, {0.06f, 0.25f, 0.3f}, {1, 1, 1}, TX_WAVES, 1);
        m.diffuse = 0.6f; m.ambient = 0.5f; m.specular = 1.f; m.shininess = 400; m.reflect = 0.1f; m.transp = 0.2f; m.ior = 1.33f; m.bump = 0.35f;
        r.push_back(m);
        m = M("Alpine Terrain", {0.29f, 0.36f, 0.15f}, {0.96f, 0.96f, 1.f}, {0.45f, 0.41f, 0.37f}, TX_ALTITUDE, 1);
        m.specular = 0.05f; m.bump = 0.3f;
        r.push_back(m);
        m = M("Red Canyon", {0.72f, 0.34f, 0.18f}, {0.88f, 0.62f, 0.42f}, {0.48f, 0.22f, 0.13f}, TX_STRATA, 1);
        m.specular = 0.05f; m.bump = 0.25f;
        r.push_back(m);
        m = M("Granite", {0.56f, 0.53f, 0.51f}, {0.34f, 0.32f, 0.31f}, {0.86f, 0.82f, 0.8f}, TX_GRANITE, 1);
        m.specular = 0.2f; m.bump = 0.2f;
        r.push_back(m);
        m = M("White Marble", {0.93f, 0.91f, 0.88f}, {0.76f, 0.75f, 0.74f}, {0.32f, 0.33f, 0.4f}, TX_MARBLE, 1);
        m.specular = 0.7f; m.shininess = 80; m.reflect = 0.08f;
        r.push_back(m);
        m = M("Mossy Rock", {0.42f, 0.41f, 0.37f}, {0.22f, 0.33f, 0.12f}, {0.6f, 0.58f, 0.5f}, TX_MOTTLED, 1);
        m.specular = 0.05f; m.bump = 0.55f;
        r.push_back(m);
        m = M("Lava Flow", {0.1f, 0.08f, 0.07f}, {0.25f, 0.1f, 0.05f}, {1.f, 0.42f, 0.06f}, TX_LAVA, 1);
        m.specular = 0.2f; m.emit = 2.2f; m.bump = 0.4f;
        r.push_back(m);
        m = M("Glacier Ice", {0.74f, 0.88f, 0.96f}, {0.9f, 0.96f, 1.f}, {1, 1, 1}, TX_MOTTLED, 1);
        m.diffuse = 0.5f; m.specular = 0.9f; m.shininess = 120; m.reflect = 0.12f; m.transp = 0.45f; m.ior = 1.31f; m.bump = 0.1f;
        r.push_back(m);
        m = M("Oak Wood", {0.56f, 0.36f, 0.19f}, {0.34f, 0.19f, 0.09f}, {1, 1, 1}, TX_WOOD, 1);
        m.specular = 0.25f;
        r.push_back(m);
        m = M("Checkerboard", {0.92f, 0.92f, 0.9f}, {0.12f, 0.12f, 0.14f}, {1, 1, 1}, TX_CHECKER, 1);
        m.specular = 0.4f; m.reflect = 0.12f;
        r.push_back(m);
        m = M("Alien Glow", {0.15f, 0.95f, 0.62f}, {0.05f, 0.4f, 0.5f}, {0.8f, 1.f, 0.9f}, TX_MOTTLED, 1);
        m.specular = 0.8f; m.shininess = 60; m.emit = 0.6f;
        r.push_back(m);
        m = M("Terracotta", {0.8f, 0.48f, 0.34f}, {0.6f, 0.32f, 0.22f}, {1, 1, 1}, TX_SOLID, 1);
        m.specular = 0.15f;
        r.push_back(m);
        m = M("Meadow Ground", {0.30f, 0.40f, 0.16f}, {0.45f, 0.42f, 0.26f}, {0.2f, 0.3f, 0.1f}, TX_MOTTLED, 1);
        m.specular = 0.02f; m.bump = 0.2f;
        r.push_back(m);
        return r;
    }();
    return v;
}

const std::vector<Sky>& skyPresets() {
    static std::vector<Sky> v = [] {
        std::vector<Sky> r;
        Sky s;
        s = Sky(); s.name = "Clear Day";
        r.push_back(s);
        s = Sky(); s.name = "Azure Puffs";
        s.zenith = {0.04f, 0.22f, 0.82f}; s.horizon = {0.55f, 0.74f, 1.f}; s.cloudCover = 0.55f; s.haze = 0.15f;
        s.sunEl = 52; s.sunAz = 120; s.hazeColor = {0.7f, 0.82f, 1.f};
        r.push_back(s);
        s = Sky(); s.name = "Golden Hour";
        s.zenith = {0.22f, 0.32f, 0.58f}; s.horizon = {1.f, 0.72f, 0.42f}; s.sunColor = {1.f, 0.72f, 0.42f};
        s.hazeColor = {1.f, 0.78f, 0.55f}; s.sunEl = 9; s.sunAz = 200; s.haze = 0.45f; s.cloudCover = 0.3f;
        s.cloudColor = {1.f, 0.85f, 0.7f};
        r.push_back(s);
        s = Sky(); s.name = "Crimson Dusk";
        s.zenith = {0.10f, 0.07f, 0.24f}; s.horizon = {0.95f, 0.36f, 0.22f}; s.sunColor = {1.f, 0.45f, 0.25f};
        s.hazeColor = {0.8f, 0.35f, 0.3f}; s.fogColor = {0.45f, 0.25f, 0.4f}; s.sunEl = 2.5f; s.sunAz = 185;
        s.haze = 0.5f; s.fog = 0.15f; s.fogHeight = 6; s.cloudCover = 0.4f; s.cloudColor = {1.f, 0.6f, 0.5f};
        s.ambient = 0.4f; s.stars = 0.3f;
        r.push_back(s);
        s = Sky(); s.name = "Moonlit Night";
        s.zenith = {0.01f, 0.015f, 0.05f}; s.horizon = {0.05f, 0.07f, 0.15f}; s.sunColor = {0.75f, 0.82f, 1.f};
        s.hazeColor = {0.08f, 0.1f, 0.18f}; s.fogColor = {0.1f, 0.12f, 0.2f}; s.sunEl = -35; s.sunAz = 20;
        s.haze = 0.2f; s.cloudCover = 0.2f; s.cloudColor = {0.6f, 0.65f, 0.8f}; s.stars = 1.f; s.ambient = 0.5f;
        r.push_back(s);
        s = Sky(); s.name = "Storm Front";
        s.zenith = {0.24f, 0.26f, 0.29f}; s.horizon = {0.55f, 0.57f, 0.58f}; s.sunColor = {0.85f, 0.85f, 0.8f};
        s.hazeColor = {0.5f, 0.52f, 0.54f}; s.cloudCover = 0.85f; s.cloudColor = {0.75f, 0.76f, 0.78f};
        s.sunPower = 0.7f; s.haze = 0.55f; s.sunEl = 30; s.ambient = 0.6f;
        r.push_back(s);
        s = Sky(); s.name = "Alien World";
        s.zenith = {0.04f, 0.28f, 0.24f}; s.horizon = {0.82f, 0.9f, 0.42f}; s.sunColor = {0.85f, 1.f, 0.6f};
        s.hazeColor = {0.6f, 0.75f, 0.4f}; s.cloudColor = {1.f, 0.8f, 0.95f}; s.sunEl = 28; s.sunAz = 230;
        s.haze = 0.4f; s.cloudCover = 0.45f; s.stars = 0.4f;
        r.push_back(s);
        s = Sky(); s.name = "Misty Valley";
        s.zenith = {0.42f, 0.52f, 0.64f}; s.horizon = {0.84f, 0.86f, 0.88f}; s.hazeColor = {0.82f, 0.84f, 0.86f};
        s.fogColor = {0.88f, 0.89f, 0.9f}; s.fog = 0.6f; s.fogHeight = 10; s.haze = 0.6f; s.cloudCover = 0.6f;
        s.sunEl = 25; s.sunPower = 0.9f;
        r.push_back(s);
        return r;
    }();
    return v;
}

// ------------------------------------------------------------------ heightmap
float Heightmap::sample(float u, float v) const {
    float x = clampf(u, 0.f, 1.f) * (n - 1), y = clampf(v, 0.f, 1.f) * (n - 1);
    int i = std::min((int)x, n - 2), j = std::min((int)y, n - 2);
    float fx = x - i, fy = y - j;
    return mixf(mixf(get(i, j), get(i + 1, j), fx), mixf(get(i, j + 1), get(i + 1, j + 1), fx), fy);
}

void Heightmap::rebuild() {
    int N = n - 1;
    nrm.resize((size_t)n * n);
    float cell = 2.f / N;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            int il = std::max(i - 1, 0), ir = std::min(i + 1, n - 1);
            int jl = std::max(j - 1, 0), jr = std::min(j + 1, n - 1);
            float dx = (get(ir, j) - get(il, j)) / ((ir - il) * cell);
            float dz = (get(i, jr) - get(i, jl)) / ((jr - jl) * cell);
            nrm[(size_t)j * n + i] = norm(V3(-dx, 1.f, -dz));
        }
    cmax.resize((size_t)N * N);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float m = std::max(std::max(get(i, j), get(i + 1, j)), std::max(get(i, j + 1), get(i + 1, j + 1)));
            cmax[(size_t)j * N + i] = m + 1e-5f;
        }
    bn = (N + bs - 1) / bs;
    bmax.assign((size_t)bn * bn, -1e9f);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float& b = bmax[(size_t)(j / bs) * bn + (i / bs)];
            b = std::max(b, cmax[(size_t)j * N + i]);
        }
    hmax = -1e9f;
    for (float b : bmax) hmax = std::max(hmax, b);
}

namespace terrain {

static V3 seedOff(uint32_t seed) {
    Rng r(seed * 7919u + 13u);
    return V3(r.range(-500, 500), r.range(-500, 500), r.range(-500, 500));
}

void normalize(Heightmap& hm) {
    float lo = 1e9f, hi = -1e9f;
    for (float v : hm.h) { lo = std::min(lo, v); hi = std::max(hi, v); }
    float d = hi - lo;
    if (d < 1e-6f) { for (float& v : hm.h) v = 0; return; }
    for (float& v : hm.h) v = (v - lo) / d;
}

void flat(Heightmap& hm, float v) { for (float& x : hm.h) x = v; }

static float radial(float u, float v) {
    float dx = u - 0.5f, dz = v - 0.5f;
    return std::sqrt(dx * dx + dz * dz) * 2.f;
}

void fractal(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            hm.at(i, j) = fbm(V3(u * 3.f, v * 3.f, 0.5f) + o, 8);
        }
    normalize(hm);
}

void mountains(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            V3 p = V3(u * 2.6f, v * 2.6f, 0.3f) + o;
            V3 w(fbm(p * 0.7f, 3) * 0.35f, fbm(p * 0.7f + V3(9, 2, 4), 3) * 0.35f, 0);
            float r = ridged(p + w, 8);
            float fall = 1.f - smooth(0.45f, 1.0f, radial(u, v));
            float base = 0.25f + 0.75f * (0.5f + 0.5f * fbm(p * 0.5f, 2));
            hm.at(i, j) = r * fall * base;
        }
    normalize(hm);
}

void ridges(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            V3 p = V3(u * 4.f, v * 4.f, 0.7f) + o;
            float r = ridged(p, 7);
            hm.at(i, j) = r * r;
        }
    normalize(hm);
}

void canyon(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            V3 p = V3(u * 2.2f, v * 2.2f, 0.1f) + o;
            float river = std::fabs(fbm(p, 4));
            float carve = smooth(0.02f, 0.28f, river);
            float detail = 0.5f + 0.5f * fbm(p * 4.f, 4);
            float h = carve * 0.8f + detail * 0.2f;
            float steps = 5.f, f = h * steps, fl = std::floor(f);
            h = (fl + smooth(0.55f, 1.f, f - fl)) / steps;
            hm.at(i, j) = h;
        }
    normalize(hm);
}

void volcano(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            float r = radial(u, v);
            float ang = std::atan2(v - 0.5f, u - 0.5f);
            float gully = fbm(V3(ang * 3.f, r * 6.f, 0) + o, 4) * 0.08f;
            float cone = std::pow(sat(1.f - r * 1.1f), 1.6f);
            float crater = smooth(0.17f, 0.05f, r) * 0.45f;
            float h = cone - crater + gully * cone + fbm(V3(u * 6, v * 6, 2) + o, 5) * 0.04f;
            hm.at(i, j) = h;
        }
    normalize(hm);
}

void dunes(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            float w = fbm(V3(u * 2, v * 2, 0) + o, 3) * 1.5f;
            float s = u * 9.f + v * 3.f + w;
            float dune = std::pow(fractf(s), 2.2f);
            float big = 0.5f + 0.5f * fbm(V3(u * 1.5f, v * 1.5f, 4) + o, 3);
            hm.at(i, j) = dune * 0.35f + big * 0.65f;
        }
    normalize(hm);
}

void erode(Heightmap& hm, uint32_t seed, int drops) {
    Rng rng(seed * 31u + 7u);
    int n = hm.n;
    const float inertia = 0.05f, capF = 4.f, minSlope = 0.01f, erodeR = 0.3f, depositR = 0.3f;
    const float evap = 0.02f, gravity = 4.f;
    auto H = [&](float x, float y, float& gx, float& gy) {
        int i = (int)x, j = (int)y;
        float fx = x - i, fy = y - j;
        float h00 = hm.get(i, j), h10 = hm.get(i + 1, j), h01 = hm.get(i, j + 1), h11 = hm.get(i + 1, j + 1);
        gx = (h10 - h00) * (1 - fy) + (h11 - h01) * fy;
        gy = (h01 - h00) * (1 - fx) + (h11 - h10) * fx;
        return h00 * (1 - fx) * (1 - fy) + h10 * fx * (1 - fy) + h01 * (1 - fx) * fy + h11 * fx * fy;
    };
    auto add = [&](float x, float y, float amt) {
        int i = (int)x, j = (int)y;
        float fx = x - i, fy = y - j;
        hm.at(i, j) += amt * (1 - fx) * (1 - fy);
        hm.at(i + 1, j) += amt * fx * (1 - fy);
        hm.at(i, j + 1) += amt * (1 - fx) * fy;
        hm.at(i + 1, j + 1) += amt * fx * fy;
    };
    float scale = 256.f / n; // keep behaviour similar for different resolutions
    for (int d = 0; d < drops; d++) {
        float x = rng.range(0, n - 1.001f), y = rng.range(0, n - 1.001f);
        float dx = 0, dy = 0, speed = 1, water = 1, sed = 0;
        for (int life = 0; life < 40; life++) {
            float gx, gy;
            float h = H(x, y, gx, gy);
            dx = dx * inertia - gx * (1 - inertia);
            dy = dy * inertia - gy * (1 - inertia);
            float l = std::sqrt(dx * dx + dy * dy);
            if (l < 1e-9f) break;
            dx /= l; dy /= l;
            float nx = x + dx, ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= n - 1.001f || ny >= n - 1.001f) break;
            float g2x, g2y;
            float dh = H(nx, ny, g2x, g2y) - h;
            float cap = std::max(-dh * speed * water * capF, minSlope * 0.01f * scale);
            if (sed > cap || dh > 0) {
                float dep = dh > 0 ? std::min(dh, sed) : (sed - cap) * depositR;
                sed -= dep;
                add(x, y, dep);
            } else {
                float er = std::min((cap - sed) * erodeR, -dh);
                add(x, y, -er);
                sed += er;
            }
            speed = std::sqrt(std::max(0.f, speed * speed - dh * gravity * 60.f));
            water *= (1 - evap);
            x = nx; y = ny;
        }
    }
    smoothen(hm);
    normalize(hm);
}

void crater(Heightmap& hm, uint32_t seed) {
    Rng rng(seed * 101u + 3u);
    float cu = rng.range(0.25f, 0.75f), cv = rng.range(0.25f, 0.75f), r = rng.range(0.07f, 0.18f);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            float d = std::sqrt((u - cu) * (u - cu) + (v - cv) * (v - cv)) / r;
            float& h = hm.at(i, j);
            if (d < 1.f) h -= 0.5f * r * (1.f - d * d) * 2.f;
            float rim = (d - 1.f) / 0.22f;
            h += 0.35f * r * std::exp(-rim * rim);
            h = sat(h);
        }
}

void terraces(Heightmap& hm, int steps) {
    for (float& h : hm.h) {
        float f = h * steps, fl = std::floor(f);
        h = (fl + smooth(0.6f, 1.f, f - fl)) / steps;
    }
}

void smoothen(Heightmap& hm) {
    int n = hm.n;
    std::vector<float> o(hm.h.size());
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float s = 0, w = 0;
            for (int b = -1; b <= 1; b++)
                for (int a = -1; a <= 1; a++) {
                    int x = clampf(i + a, 0, n - 1), y = clampf(j + b, 0, n - 1);
                    float k = (a == 0 ? 2.f : 1.f) * (b == 0 ? 2.f : 1.f);
                    s += hm.get(x, y) * k;
                    w += k;
                }
            o[(size_t)j * n + i] = s / w;
        }
    hm.h.swap(o);
}

void sharpen(Heightmap& hm) {
    Heightmap b = hm;
    smoothen(b);
    for (size_t i = 0; i < hm.h.size(); i++) hm.h[i] = sat(hm.h[i] + (hm.h[i] - b.h[i]) * 1.5f);
}

void raise(Heightmap& hm, float amt) { for (float& h : hm.h) h = sat(h + amt); }
void invert(Heightmap& hm) { for (float& h : hm.h) h = 1.f - h; }

void edgeFade(Heightmap& hm) {
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            hm.at(i, j) *= 1.f - smooth(0.6f, 1.0f, radial(u, v));
        }
}

void addNoise(Heightmap& hm, uint32_t seed) {
    V3 o = seedOff(seed + 99);
    int n = hm.n;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float u = (float)i / (n - 1), v = (float)j / (n - 1);
            hm.at(i, j) = sat(hm.at(i, j) + fbm(V3(u * 12, v * 12, 1) + o, 4) * 0.05f);
        }
}

void resample(Heightmap& hm, int nn) {
    if (nn == hm.n) return;
    Heightmap o;
    o.resize(nn);
    for (int j = 0; j < nn; j++)
        for (int i = 0; i < nn; i++) o.at(i, j) = hm.sample((float)i / (nn - 1), (float)j / (nn - 1));
    hm.n = nn;
    hm.h.swap(o.h);
}

void brush(Heightmap& hm, float u, float v, float radius, float amount) {
    int n = hm.n;
    float ci = u * (n - 1), cj = v * (n - 1), r = radius * (n - 1);
    int i0 = std::max(0, (int)(ci - r)), i1 = std::min(n - 1, (int)(ci + r) + 1);
    int j0 = std::max(0, (int)(cj - r)), j1 = std::min(n - 1, (int)(cj + r) + 1);
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++) {
            float d = std::sqrt((i - ci) * (i - ci) + (j - cj) * (j - cj)) / r;
            if (d >= 1) continue;
            float w = 0.5f + 0.5f * std::cos(d * PI);
            hm.at(i, j) = sat(hm.at(i, j) + amount * w);
        }
}

}  // namespace terrain

// ------------------------------------------------------------------ objects
void Object::objBounds(V3& lo, V3& hi) const {
    switch (type) {
        case OT_TERRAIN: lo = {-1, 0, -1}; hi = {1, 1, 1}; break;
        case OT_STONE: lo = V3(-1.45f); hi = V3(1.45f); break;
        case OT_TORUS: lo = {-1.36f, -0.36f, -1.36f}; hi = {1.36f, 0.36f, 1.36f}; break;
        case OT_DISC: lo = {-1, -0.01f, -1}; hi = {1, 0.01f, 1}; break;
        case OT_LIGHT: lo = V3(-0.5f); hi = V3(0.5f); break;
        default: lo = V3(-1); hi = V3(1); break;
    }
}

void Object::update() {
    if (isInfinitePlane(type)) { rot = V3(0); }
    if (type == OT_LIGHT) { rot = V3(0); }
    xf.set(pos, rot, scl);
    V3 lo, hi;
    objBounds(lo, hi);
    bbLo = V3(INF); bbHi = V3(-INF);
    for (int k = 0; k < 8; k++) {
        V3 c((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z);
        V3 w = xf.toWorld(c);
        bbLo = vmin(bbLo, w);
        bbHi = vmax(bbHi, w);
    }
}

static Material presetByName(const char* n) {
    for (auto& m : materialPresets())
        if (m.name == n) return m;
    return Material();
}

Object makeObject(int type, uint32_t seed) {
    Object o;
    o.type = type;
    o.seed = seed;
    o.name = objTypeName(type);
    switch (type) {
        case OT_WATER: o.mat = presetByName("Ocean Water"); o.pos = {0, 0, 0}; break;
        case OT_GROUND: o.mat = presetByName("Meadow Ground"); o.pos = {0, -0.2f, 0}; break;
        case OT_CLOUD:
            o.mat = Material(); o.mat.name = "Cumulus"; o.mat.c1 = {1, 1, 1}; o.mat.c2 = {0.6f, 0.62f, 0.7f};
            o.mat.texScale = 1.f; o.mat.transp = 0.45f; // transp = coverage threshold
            o.pos = {0, 120, 0};
            break;
        case OT_TERRAIN: {
            o.mat = presetByName("Alpine Terrain");
            auto hm = std::make_shared<Heightmap>();
            hm->resize(256);
            terrain::mountains(*hm, seed);
            terrain::erode(*hm, seed, 40000);
            hm->rebuild();
            o.hm = hm;
            o.scl = {30, 14, 30};
            break;
        }
        case OT_STONE: o.mat = presetByName("Granite"); o.scl = V3(2.5f); o.pos = {0, 2, 0}; break;
        case OT_LIGHT: o.pos = {0, 12, 0}; o.scl = V3(1); o.lightPower = 1.f; break;
        case OT_DISC: o.scl = V3(5, 1, 5); o.pos = {0, 0.5f, 0}; break;
        case OT_TORUS: o.scl = V3(4); o.pos = {0, 4, 0}; break;
        default: o.scl = V3(4); o.pos = {0, 4, 0}; break;
    }
    o.update();
    return o;
}

Scene emptyScene() {
    Scene s;
    s.sky = skyPresets()[0];
    Object g = makeObject(OT_GROUND, 1);
    g.mat = presetByName("Checkerboard");
    g.mat.texScale = 1.f;
    g.pos.y = 0;
    g.update();
    s.objs.push_back(g);
    s.cam = Camera();
    s.cam.target = {0, 4, 0};
    s.cam.dist = 40;
    s.cam.pitch = 12;
    s.cam.yaw = 20;
    return s;
}

Scene defaultScene() {
    Scene s;
    s.sky = skyPresets()[1];
    s.sky.sunAz = 38;
    s.sky.sunEl = 32;

    Object ground = makeObject(OT_GROUND, 1);
    ground.pos.y = -3;
    ground.update();
    s.objs.push_back(ground);

    Object water = makeObject(OT_WATER, 2);
    water.update();
    s.objs.push_back(water);

    Object t1 = makeObject(OT_TERRAIN, 7);
    t1.name = "Peaks";
    t1.pos = {-8, -4, -95};
    t1.scl = {70, 34, 55};
    t1.update();
    s.objs.push_back(t1);

    Object t2 = makeObject(OT_TERRAIN, 21);
    {
        auto hm = std::make_shared<Heightmap>();
        hm->resize(256);
        terrain::fractal(*hm, 21);
        terrain::edgeFade(*hm);
        terrain::erode(*hm, 21, 30000);
        hm->rebuild();
        t2.hm = hm;
    }
    t2.name = "Island";
    t2.mat = presetByName("Red Canyon");
    t2.pos = {38, -3, -40};
    t2.scl = {26, 11, 22};
    t2.rot = {0, 30, 0};
    t2.update();
    s.objs.push_back(t2);

    Object sph = makeObject(OT_SPHERE, 3);
    sph.name = "Chrome Sphere";
    sph.mat = presetByName("Chrome");
    sph.pos = {-6, 6.5f, -18};
    sph.scl = V3(5);
    sph.update();
    s.objs.push_back(sph);

    Object pyr = makeObject(OT_PYRAMID, 4);
    pyr.name = "Marble Pyramid";
    pyr.mat = presetByName("White Marble");
    pyr.pos = {10, 3.2f, -12};
    pyr.scl = {3.5f, 4.f, 3.5f};
    pyr.rot = {0, 25, 0};
    pyr.update();
    s.objs.push_back(pyr);

    for (int i = 0; i < 3; i++) {
        Object st = makeObject(OT_STONE, 40 + i);
        st.name = "Stone";
        V3 p[3] = {{4, 0.4f, -6}, {-15, 0.3f, -9}, {17, 0.2f, -2}};
        float sc[3] = {2.2f, 3.0f, 1.6f};
        st.pos = p[i];
        st.scl = {sc[i], sc[i] * 0.7f, sc[i] * 1.1f};
        st.rot = {0, i * 70.f, 0};
        if (i == 1) st.mat = presetByName("Mossy Rock");
        st.update();
        s.objs.push_back(st);
    }

    s.cam = Camera();
    s.cam.target = {0, 7, -30};
    s.cam.dist = 52;
    s.cam.yaw = 6;
    s.cam.pitch = 4;
    s.cam.fov = 58;
    return s;
}

// ------------------------------------------------------------------ camera
void Camera::update(float asp) {
    aspect = asp;
    tanH = std::tan(rad(clampf(fov, 5.f, 150.f)) * 0.5f);
    switch (view) {
        case VIEW_TOP:
            fwd = {0, -1, 0}; right = {1, 0, 0}; up = {0, 0, -1};
            pos = target - fwd * 600.f;
            return;
        case VIEW_FRONT:
            fwd = {0, 0, -1}; right = {1, 0, 0}; up = {0, 1, 0};
            pos = target - fwd * 600.f;
            return;
        case VIEW_SIDE:
            fwd = {-1, 0, 0}; right = {0, 0, -1}; up = {0, 1, 0};
            pos = target - fwd * 600.f;
            return;
        default: break;
    }
    float cy = std::cos(rad(yaw)), sy = std::sin(rad(yaw));
    float cp = std::cos(rad(pitch)), sp = std::sin(rad(pitch));
    pos = target + V3(cp * sy, sp, cp * cy) * dist;
    fwd = norm(target - pos);
    right = norm(cross(fwd, V3(0, 1, 0)));
    up = cross(right, fwd);
}

Ray Camera::ray(float px, float py, int W, int H) const {
    float sx = (2.f * px / W - 1.f), sy = (1.f - 2.f * py / H);
    Ray r;
    if (isOrtho()) {
        r.o = pos + right * (sx * ortho * aspect) + up * (sy * ortho);
        r.d = fwd;
    } else {
        r.o = pos;
        r.d = norm(fwd + right * (sx * tanH * aspect) + up * (sy * tanH));
    }
    return r;
}

void Camera::camToScreen(const V3& c, float W, float H, float& sx, float& sy) const {
    if (isOrtho()) {
        sx = W * 0.5f + c.x / (ortho * aspect) * W * 0.5f;
        sy = H * 0.5f - c.y / ortho * H * 0.5f;
    } else {
        sx = W * 0.5f + c.x / (c.z * tanH * aspect) * W * 0.5f;
        sy = H * 0.5f - c.y / (c.z * tanH) * H * 0.5f;
    }
}

// ------------------------------------------------------------------ file I/O
static void wv(std::ostream& o, const V3& v) { o << v.x << ' ' << v.y << ' ' << v.z << ' '; }
static V3 rv(std::istream& i) { V3 v; i >> v.x >> v.y >> v.z; return v; }
static std::string enc(const std::string& s) {
    std::string r;
    for (char c : s) r += (c == ' ' ? '_' : c);
    return r.empty() ? "_" : r;
}
static std::string dec(const std::string& s) {
    std::string r;
    for (char c : s) r += (c == '_' ? ' ' : c);
    return r;
}

// file paths may hold spaces and underscores: percent-encode anything unusual
static std::string encPath(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string r;
    for (unsigned char c : s) {
        if (c <= 32 || c == '%' || c >= 127) { r += '%'; r += hex[c >> 4]; r += hex[c & 15]; }
        else r += (char)c;
    }
    return r.empty() ? "%00" : r;
}
static std::string decPath(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        auto hx = [](char c) {
            return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        };
        if (s[i] == '%' && i + 2 < s.size() && hx(s[i + 1]) >= 0 && hx(s[i + 2]) >= 0) {
            int v = hx(s[i + 1]) * 16 + hx(s[i + 2]);
            if (v) r += (char)v;
            i += 2;
        } else r += s[i];
    }
    return r;
}

static void writeMat(std::ostream& o, const Material& m) {
    o << "mat " << enc(m.name) << ' ';
    wv(o, m.c1); wv(o, m.c2); wv(o, m.c3);
    o << m.tex << ' ' << m.texScale << ' ' << m.diffuse << ' ' << m.ambient << ' ' << m.specular << ' '
      << m.shininess << ' ' << m.metallic << ' ' << m.reflect << ' ' << m.transp << ' ' << m.ior << ' '
      << m.bump << ' ' << m.emit << '\n';
    if (!m.imagePath.empty()) o << "img " << m.mapping << ' ' << encPath(m.imagePath) << '\n';
}
static void readMat(std::istream& i, Material& m) {
    std::string n;
    i >> n;
    m.name = dec(n);
    m.c1 = rv(i); m.c2 = rv(i); m.c3 = rv(i);
    i >> m.tex >> m.texScale >> m.diffuse >> m.ambient >> m.specular >> m.shininess >> m.metallic >> m.reflect >>
        m.transp >> m.ior >> m.bump >> m.emit;
    m.tex = std::max(0, std::min(TX_COUNT - 1, m.tex));
}

bool saveScene(const Scene& s, const std::string& path) {
    std::ofstream o(path);
    if (!o) return false;
    o << "MIRADOR3D 1\n";
    const Sky& k = s.sky;
    o << "sky " << enc(k.name) << ' ' << k.sunAz << ' ' << k.sunEl << ' ';
    wv(o, k.zenith); wv(o, k.horizon); wv(o, k.sunColor); wv(o, k.hazeColor); wv(o, k.fogColor); wv(o, k.cloudColor);
    o << k.sunPower << ' ' << k.ambient << ' ' << k.haze << ' ' << k.fog << ' ' << k.fogHeight << ' ' << k.cloudCover
      << ' ' << k.cloudHeight << ' ' << k.cloudScale << ' ' << k.stars << ' ' << (int)k.shadows << '\n';
    const Camera& c = s.cam;
    o << "cam ";
    wv(o, c.target);
    o << c.yaw << ' ' << c.pitch << ' ' << c.dist << ' ' << c.fov << ' ' << c.view << ' ' << c.ortho << '\n';
    const RenderOpts& r = s.render;
    o << "render " << r.width << ' ' << r.height << ' ' << r.aa << ' ' << r.depth << ' ' << (int)r.shadows << ' '
      << r.exposure << ' ' << (int)r.frame << '\n';
    for (auto& ob : s.objs) {
        o << "obj " << ob.type << ' ' << enc(ob.name) << ' ' << ob.seed << '\n';
        o << "xf "; wv(o, ob.pos); wv(o, ob.rot); wv(o, ob.scl); o << '\n';
        writeMat(o, ob.mat);
        o << "light "; wv(o, ob.lightColor); o << ob.lightPower << '\n';
        if (ob.hm) {
            o << "hm " << ob.hm->n << '\n';
            char buf[8];
            for (size_t i = 0; i < ob.hm->h.size(); i++) {
                std::snprintf(buf, sizeof buf, "%04x", (unsigned)(sat(ob.hm->h[i]) * 65535.f + 0.5f));
                o << buf;
                if (i % 64 == 63) o << '\n';
            }
            o << '\n';
        }
        o << "end\n";
    }
    return (bool)o;
}

void RenderOpts::clampAll() {
    width = std::max(16, std::min(7680, width));
    height = std::max(16, std::min(7680, height));
    // keep the image under ~33 megapixels (8K UHD) so it fits in memory
    const double maxPx = 7680.0 * 4320.0;
    if ((double)width * height > maxPx) height = std::max(16, (int)(maxPx / width));
    aa = std::max(0, std::min(3, aa));
    depth = std::max(1, std::min(12, depth));
    exposure = clampf(exposure, 0.25f, 4.f);
}

bool loadScene(Scene& s, const std::string& path, std::string& err) {
    std::ifstream in(path);
    if (!in) { err = "Cannot open file"; return false; }
    std::string magic; int ver = 0;
    in >> magic >> ver;
    if (magic != "MIRADOR3D") { err = "Not a Mirador 3D scene"; return false; }
    Scene ns;
    ns.objs.clear();
    std::string tok;
    Object* cur = nullptr;
    while (in >> tok) {
        if (tok == "sky") {
            Sky& k = ns.sky;
            std::string n; in >> n; k.name = dec(n);
            in >> k.sunAz >> k.sunEl;
            k.zenith = rv(in); k.horizon = rv(in); k.sunColor = rv(in); k.hazeColor = rv(in); k.fogColor = rv(in);
            k.cloudColor = rv(in);
            int sh = 1;
            in >> k.sunPower >> k.ambient >> k.haze >> k.fog >> k.fogHeight >> k.cloudCover >> k.cloudHeight >>
                k.cloudScale >> k.stars >> sh;
            k.shadows = sh != 0;
        } else if (tok == "render") {
            RenderOpts& r = ns.render;
            int sh = 1, fr = 1;
            in >> r.width >> r.height >> r.aa >> r.depth >> sh >> r.exposure >> fr;
            r.shadows = sh != 0;
            r.frame = fr != 0;
            r.clampAll();
        } else if (tok == "cam") {
            Camera& c = ns.cam;
            c.target = rv(in);
            in >> c.yaw >> c.pitch >> c.dist >> c.fov >> c.view >> c.ortho;
        } else if (tok == "obj") {
            ns.objs.emplace_back();
            cur = &ns.objs.back();
            std::string n;
            in >> cur->type >> n >> cur->seed;
            cur->type = std::max(0, std::min(OT_COUNT - 1, cur->type));
            cur->name = dec(n);
        } else if (tok == "xf" && cur) {
            cur->pos = rv(in); cur->rot = rv(in); cur->scl = rv(in);
        } else if (tok == "mat" && cur) {
            readMat(in, cur->mat);
        } else if (tok == "img" && cur) {
            std::string p;
            in >> cur->mat.mapping >> p;
            cur->mat.mapping = std::max(0, std::min(TM_COUNT - 1, cur->mat.mapping));
            cur->mat.imagePath = decPath(p);
        } else if (tok == "light" && cur) {
            cur->lightColor = rv(in);
            in >> cur->lightPower;
        } else if (tok == "hm" && cur) {
            int n = 0;
            in >> n;
            if (n < 2 || n > 2048) { err = "Bad heightmap"; return false; }
            auto hm = std::make_shared<Heightmap>();
            hm->resize(n);
            size_t idx = 0, total = (size_t)n * n;
            std::string line;
            while (idx < total && in >> line) {
                for (size_t p = 0; p + 4 <= line.size() && idx < total; p += 4)
                    hm->h[idx++] = std::stoul(line.substr(p, 4), nullptr, 16) / 65535.f;
            }
            hm->rebuild();
            cur->hm = hm;
        } else if (tok == "end") {
            if (cur && cur->type == OT_TERRAIN && !cur->hm) {
                auto hm = std::make_shared<Heightmap>();
                hm->resize(64);
                hm->rebuild();
                cur->hm = hm;
            }
            cur = nullptr;
        } else {
            err = "Unexpected token: " + tok;
            return false;
        }
    }
    ns.updateAll();
    s = std::move(ns);
    return true;
}
