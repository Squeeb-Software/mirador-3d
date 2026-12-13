// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - raytracer
#include "raytrace.h"
#include <chrono>
#include "noise.h"

static constexpr float EPS = 0.02f;

void RScene::prepare(const Scene& s, float aspect, float frameScale) {
    sc = s;
    sc.updateAll();
    sc.cam.update(aspect);
    sc.cam.tanH *= frameScale;
    sc.cam.ortho *= frameScale;
    maxDepth = std::max(1, std::min(12, s.render.depth));
    exposure = clampf(s.render.exposure, 0.25f, 4.f);
    if (!s.render.shadows) sc.sky.shadows = false;
    const Sky& k = sc.sky;
    sunDir = k.sunDir();
    moonDir = norm(V3(-sunDir.x, std::fabs(sunDir.y) + 0.15f, -sunDir.z));
    sunVis = smooth(-0.06f, 0.06f, sunDir.y);
    moonVis = smooth(-0.02f, -0.15f, sunDir.y);
    moonCol = k.sunColor * (k.sunPower * 0.32f * moonVis);
    if (sunVis > 0.001f) {
        keyDir = sunDir;
        V3 redden = mix(V3(1.f, 0.55f, 0.3f), V3(1.f), smooth(0.0f, 0.3f, sunDir.y));
        keyCol = k.sunColor * redden * (k.sunPower * sunVis);
    } else {
        keyDir = moonDir;
        keyCol = moonCol;
    }
    cloudOff = V3(31.7f, 0, 77.3f);
    lights.clear();
    for (size_t i = 0; i < sc.objs.size(); i++)
        if (sc.objs[i].type == OT_LIGHT) lights.push_back((int)i);
    tBias = sc.cam.isOrtho() ? 560.f : 0.f;
}

// ------------------------------------------------------------------ primitives (object space)
static bool hitSphere(const V3& o, const V3& d, float tmin, float tmax, float& t, V3& n) {
    float a = dot(d, d), b = dot(o, d), c = dot(o, o) - 1.f;
    float disc = b * b - a * c;
    if (disc < 0) return false;
    float s = std::sqrt(disc);
    float t0 = (-b - s) / a;
    if (t0 <= tmin || t0 >= tmax) {
        t0 = (-b + s) / a;
        if (t0 <= tmin || t0 >= tmax) return false;
    }
    t = t0;
    n = o + d * t0;
    return true;
}

static bool hitConvex(const V3& o, const V3& d, const V3* N, const float* D, int np, float tmin, float tmax,
                      float& t, V3& n) {
    float tn = -INF, tf = INF;
    int in = -1, out = -1;
    for (int i = 0; i < np; i++) {
        float den = dot(N[i], d), dist = D[i] - dot(N[i], o);
        if (std::fabs(den) < 1e-14f) {
            if (dist < 0) return false;
            continue;
        }
        float tt = dist / den;
        if (den < 0) {
            if (tt > tn) { tn = tt; in = i; }
        } else {
            if (tt < tf) { tf = tt; out = i; }
        }
        if (tn > tf) return false;
    }
    if (in >= 0 && tn > tmin && tn < tmax) { t = tn; n = N[in]; return true; }
    if (out >= 0 && tf > tmin && tf < tmax) { t = tf; n = N[out]; return true; }
    return false;
}

static const V3 CUBE_N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
static const float CUBE_D[6] = {1, 1, 1, 1, 1, 1};
static const V3 PYR_N[5] = {{0, -1, 0}, {2, 1, 0}, {-2, 1, 0}, {0, 1, 2}, {0, 1, -2}};
static const float PYR_D[5] = {1, 1, 1, 1, 1};

static bool hitCylinder(const V3& o, const V3& d, float tmin, float tmax, float& t, V3& n) {
    bool found = false;
    float best = tmax;
    float a = d.x * d.x + d.z * d.z, b = o.x * d.x + o.z * d.z, c = o.x * o.x + o.z * o.z - 1.f;
    if (a > 1e-14f) {
        float disc = b * b - a * c;
        if (disc >= 0) {
            float s = std::sqrt(disc);
            float ts[2] = {(-b - s) / a, (-b + s) / a};
            for (float tt : ts) {
                if (tt > tmin && tt < best) {
                    float y = o.y + d.y * tt;
                    if (std::fabs(y) <= 1.f) {
                        best = tt; found = true;
                        V3 p = o + d * tt;
                        n = {p.x, 0, p.z};
                        break;
                    }
                }
            }
        }
    }
    if (std::fabs(d.y) > 1e-14f) {
        for (float cy : {-1.f, 1.f}) {
            float tt = (cy - o.y) / d.y;
            if (tt > tmin && tt < best) {
                V3 p = o + d * tt;
                if (p.x * p.x + p.z * p.z <= 1.f) { best = tt; found = true; n = {0, cy, 0}; }
            }
        }
    }
    if (found) t = best;
    return found;
}

static bool hitCone(const V3& o, const V3& d, float tmin, float tmax, float& t, V3& n) {
    const float k = 0.25f;
    bool found = false;
    float best = tmax;
    float A = d.x * d.x + d.z * d.z - k * d.y * d.y;
    float B = 2.f * (o.x * d.x + o.z * d.z) + 2.f * k * (1.f - o.y) * d.y;
    float C = o.x * o.x + o.z * o.z - k * (1.f - o.y) * (1.f - o.y);
    float ts[2];
    int nt = 0;
    if (std::fabs(A) < 1e-12f) {
        if (std::fabs(B) > 1e-12f) ts[nt++] = -C / B;
    } else {
        float disc = B * B - 4 * A * C;
        if (disc >= 0) {
            float s = std::sqrt(disc);
            float t0 = (-B - s) / (2 * A), t1 = (-B + s) / (2 * A);
            if (t0 > t1) std::swap(t0, t1);
            ts[nt++] = t0; ts[nt++] = t1;
        }
    }
    for (int i = 0; i < nt; i++) {
        float tt = ts[i];
        if (tt > tmin && tt < best) {
            V3 p = o + d * tt;
            if (p.y >= -1.f && p.y <= 1.f) {
                best = tt; found = true;
                n = {p.x, k * (1.f - p.y), p.z};
                break;
            }
        }
    }
    if (std::fabs(d.y) > 1e-14f) {
        float tt = (-1.f - o.y) / d.y;
        if (tt > tmin && tt < best) {
            V3 p = o + d * tt;
            if (p.x * p.x + p.z * p.z <= 1.f) { best = tt; found = true; n = {0, -1, 0}; }
        }
    }
    if (found) t = best;
    return found;
}

static bool hitDisc(const V3& o, const V3& d, float tmin, float tmax, float& t, V3& n) {
    if (std::fabs(d.y) < 1e-14f) return false;
    float tt = -o.y / d.y;
    if (tt <= tmin || tt >= tmax) return false;
    V3 p = o + d * tt;
    if (p.x * p.x + p.z * p.z > 1.f) return false;
    t = tt;
    n = {0, 1, 0};
    return true;
}

static inline float sdTorus(const V3& p) {
    float q = std::sqrt(p.x * p.x + p.z * p.z) - 1.f;
    return std::sqrt(q * q + p.y * p.y) - 0.35f;
}
static inline V3 stoneOffset(uint32_t seed) {
    return V3((seed * 37u % 1000) * 0.731f, (seed * 61u % 1000) * 0.377f, (seed * 13u % 1000) * 0.519f);
}
static inline float sdStone(const V3& p, const V3& off) {
    V3 q = p * V3(1.f, 1.15f, 1.f);
    return len(q) - 1.f + 0.32f * fbm(p * 1.25f + off, 4) + 0.03f * perlin(p * 7.f + off);
}

float stoneRadius(const V3& dir, uint32_t seed) {
    V3 off = stoneOffset(seed);
    float r = 1.f;
    for (int i = 0; i < 6; i++) r -= sdStone(dir * r, off) * 0.8f;
    return clampf(r, 0.3f, 1.45f);
}

template <typename F>
static bool marchSDF(const V3& o, const V3& d, float tmin, float tmax, float bound, float step, F sdf, float& t,
                     V3& n) {
    float L = len(d);
    if (L < 1e-20f) return false;
    V3 dn = d / L;
    float b = dot(o, dn), c = dot(o, o) - bound * bound;
    float disc = b * b - c;
    if (disc < 0) return false;
    float s = std::sqrt(disc);
    float t0 = std::max(-b - s, tmin * L), t1 = std::min(-b + s, tmax * L);
    if (t0 > t1) return false;
    float tt = t0;
    for (int i = 0; i < 160; i++) {
        V3 p = o + dn * tt;
        float dist = sdf(p);
        if (dist < 4e-4f * (1.f + tt)) {
            if (tt / L <= tmin) { tt += 2e-3f; continue; }
            t = tt / L;
            const float e = 1e-3f;
            n = V3(sdf(p + V3(e, 0, 0)) - sdf(p - V3(e, 0, 0)), sdf(p + V3(0, e, 0)) - sdf(p - V3(0, e, 0)),
                   sdf(p + V3(0, 0, e)) - sdf(p - V3(0, 0, e)));
            return true;
        }
        tt += std::max(dist * step, 1e-4f);
        if (tt > t1) break;
    }
    return false;
}

static inline bool hitTri(const V3& o, const V3& d, const V3& a, const V3& b, const V3& c, float& t, float& u,
                          float& v) {
    V3 e1 = b - a, e2 = c - a;
    V3 p = cross(d, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-18f) return false;
    float inv = 1.f / det;
    V3 s = o - a;
    u = dot(s, p) * inv;
    if (u < -1e-5f || u > 1.00001f) return false;
    V3 q = cross(s, e1);
    v = dot(d, q) * inv;
    if (v < -1e-5f || u + v > 1.00001f) return false;
    t = dot(e2, q) * inv;
    return true;
}

static bool hitTerrain(const Heightmap& hm, const V3& o, const V3& d, float tmin, float tmax, float& tHit, V3& n) {
    float t0 = tmin, t1 = tmax;
    if (!rayBox(o, d, V3(-1, 0, -1), V3(1, hm.hmax, 1), t0, t1)) return false;
    const int N = hm.n - 1;
    const float cs = 2.f / N, invcs = N * 0.5f;
    V3 p = o + d * t0;
    int ix = std::max(0, std::min(N - 1, (int)((p.x + 1.f) * invcs)));
    int iz = std::max(0, std::min(N - 1, (int)((p.z + 1.f) * invcs)));
    int sx = d.x > 0 ? 1 : -1, sz = d.z > 0 ? 1 : -1;
    bool mx = std::fabs(d.x) > 1e-14f, mz = std::fabs(d.z) > 1e-14f;
    float tdx = mx ? cs / std::fabs(d.x) : INF, tdz = mz ? cs / std::fabs(d.z) : INF;
    float tmx = mx ? ((-1.f + (ix + (sx > 0 ? 1 : 0)) * cs) - o.x) / d.x : INF;
    float tmz = mz ? ((-1.f + (iz + (sz > 0 ? 1 : 0)) * cs) - o.z) / d.z : INF;
    float tEnter = t0;
    const float* H = hm.h.data();
    const int n1 = hm.n;
    for (int guard = 0; guard < 4 * hm.n + 8; guard++) {
        float tExit = std::min(std::min(tmx, tmz), t1);
        float yA = o.y + d.y * tEnter, yB = o.y + d.y * tExit;
        if (d.y >= 0 && yA > hm.hmax) return false;
        // coarse block skip
        int bi = ix / hm.bs, bj = iz / hm.bs;
        if (std::min(yA, yB) <= hm.cmax[(size_t)iz * N + ix] && std::min(yA, yB) <= hm.bmax[(size_t)bj * hm.bn + bi]) {
            float x0 = -1.f + ix * cs, x1 = x0 + cs, z0 = -1.f + iz * cs, z1 = z0 + cs;
            V3 v00(x0, H[iz * n1 + ix], z0), v10(x1, H[iz * n1 + ix + 1], z0);
            V3 v01(x0, H[(iz + 1) * n1 + ix], z1), v11(x1, H[(iz + 1) * n1 + ix + 1], z1);
            float best = INF, tt, u, v;
            int which = 0;
            float bu = 0, bv = 0;
            if (hitTri(o, d, v00, v10, v11, tt, u, v) && tt > tmin && tt < tmax && tt < best) {
                best = tt; which = 1; bu = u; bv = v;
            }
            if (hitTri(o, d, v00, v11, v01, tt, u, v) && tt > tmin && tt < tmax && tt < best) {
                best = tt; which = 2; bu = u; bv = v;
            }
            if (which) {
                const V3* NR = hm.nrm.data();
                V3 n00 = NR[iz * n1 + ix], n10 = NR[iz * n1 + ix + 1], n01 = NR[(iz + 1) * n1 + ix],
                   n11 = NR[(iz + 1) * n1 + ix + 1];
                if (which == 1) n = n00 * (1 - bu - bv) + n10 * bu + n11 * bv;
                else n = n00 * (1 - bu - bv) + n11 * bu + n01 * bv;
                tHit = best;
                return true;
            }
        }
        if (tExit >= t1) break;
        if (tmx < tmz) {
            ix += sx;
            if (ix < 0 || ix >= N) break;
            tEnter = tmx;
            tmx += tdx;
        } else {
            iz += sz;
            if (iz < 0 || iz >= N) break;
            tEnter = tmz;
            tmz += tdz;
        }
    }
    return false;
}

static bool hitObject(const Object& ob, const Ray& r, float tmin, float tmax, float& t, V3& nObj, V3& pObj) {
    if (isInfinitePlane(ob.type)) {
        if (std::fabs(r.d.y) < 1e-9f) return false;
        float tt = (ob.pos.y - r.o.y) / r.d.y;
        if (tt <= tmin || tt >= tmax) return false;
        t = tt;
        nObj = {0, 1, 0};
        pObj = r.o + r.d * tt - ob.pos;
        return true;
    }
    if (ob.type == OT_LIGHT) return false;
    float b0 = tmin, b1 = tmax;
    if (!rayBox(r.o, r.d, ob.bbLo, ob.bbHi, b0, b1)) return false;
    V3 o = ob.xf.toObj(r.o), d = ob.xf.dirToObj(r.d);
    bool hit = false;
    switch (ob.type) {
        case OT_SPHERE: hit = hitSphere(o, d, tmin, tmax, t, nObj); break;
        case OT_CUBE: hit = hitConvex(o, d, CUBE_N, CUBE_D, 6, tmin, tmax, t, nObj); break;
        case OT_PYRAMID: hit = hitConvex(o, d, PYR_N, PYR_D, 5, tmin, tmax, t, nObj); break;
        case OT_CYLINDER: hit = hitCylinder(o, d, tmin, tmax, t, nObj); break;
        case OT_CONE: hit = hitCone(o, d, tmin, tmax, t, nObj); break;
        case OT_DISC: hit = hitDisc(o, d, tmin, tmax, t, nObj); break;
        case OT_TORUS: hit = marchSDF(o, d, tmin, tmax, 1.37f, 0.9f, sdTorus, t, nObj); break;
        case OT_STONE: {
            V3 off = stoneOffset(ob.seed);
            hit = marchSDF(o, d, tmin, tmax, 1.46f, 0.45f, [&](const V3& p) { return sdStone(p, off); }, t, nObj);
            break;
        }
        case OT_TERRAIN:
            if (ob.hm) hit = hitTerrain(*ob.hm, o, d, tmin, tmax, t, nObj);
            break;
        default: break;
    }
    if (hit) pObj = o + d * t;
    return hit;
}

bool intersectScene(const Scene& sc, const Ray& r, float tmin, float tmax, Hit& h, bool skipClouds) {
    bool any = false;
    h.t = tmax;
    for (size_t i = 0; i < sc.objs.size(); i++) {
        const Object& ob = sc.objs[i];
        if (skipClouds && ob.type == OT_CLOUD) continue;
        float t;
        V3 n, p;
        if (hitObject(ob, r, tmin, h.t, t, n, p)) {
            h.t = t;
            h.obj = (int)i;
            h.nObj = n;
            h.pObj = p;
            any = true;
        }
    }
    return any;
}

// ------------------------------------------------------------------ sky
static inline float cloudDens(float x, float z, float cover, float scale, const V3& off) {
    if (cover <= 0.001f) return 0;
    V3 q = V3(x, z, 0.f) * (0.0022f * scale) + off;
    float n = 0.5f + 0.5f * fbm(q, 6);
    float th = 1.f - cover;
    float d = smooth(th, th + 0.28f, n);
    return std::pow(d, 0.75f);
}

static V3 cloudLight(const RScene& rs, float dens, float densToLight, float cs, const V3& cloudCol) {
    const Sky& k = rs.sc.sky;
    float lit = 1.f - 0.6f * densToLight;
    V3 light = rs.keyCol * lit * 0.85f + mix(k.horizon, k.zenith, 0.4f) * (k.ambient * 0.9f);
    V3 c = cloudCol * light;
    c += rs.keyCol * (std::pow(std::max(cs, 0.f), 10.f) * 0.7f * (1.f - dens));  // silver lining
    return c;
}

static V3 skyColor(const RScene& rs, const V3& o, const V3& d) {
    const Sky& k = rs.sc.sky;
    float y = d.y, yy = std::max(y, 0.f);
    float t = std::pow(1.f - yy, 3.5f);
    V3 col = mix(k.zenith, k.horizon, t);
    col = mix(col, k.hazeColor, k.haze * 0.55f * std::pow(1.f - yy, 10.f));
    if (y < 0) col = mix(k.horizon, k.horizon * 0.55f + k.hazeColor * 0.2f, std::min(1.f, -y * 4.f));

    // stars
    float night = 1.f - smooth(-0.08f, 0.2f, rs.sunDir.y);
    if (k.stars > 0 && y > 0 && night > 0) {
        V3 q = d * 220.f;
        int cx = (int)std::floor(q.x), cy = (int)std::floor(q.y), cz = (int)std::floor(q.z);
        float h = hash3i(cx, cy, cz);
        if (h > 0.985f) {
            V3 c(cx + 0.5f, cy + 0.5f, cz + 0.5f);
            float dd = len(q - c);
            float b = (h - 0.985f) / 0.015f;
            col += V3(0.9f, 0.92f, 1.f) * (smooth(0.45f, 0.1f, dd) * b * 1.6f * k.stars * night * smooth(0.f, 0.2f, y));
        }
    }
    // moon
    if (rs.moonVis > 0) {
        float cm = dot(d, rs.moonDir);
        float r = std::cos(rad(1.6f));
        float disk = smooth(r - 0.00015f, r + 0.00015f, cm);
        V3 mc = V3(0.92f, 0.93f, 1.f) * 1.25f;
        // simple crater shading
        V3 mp = (d - rs.moonDir) * 60.f;
        float crat = 0.85f + 0.15f * fbm(mp * 3.f, 3);
        col = mix(col, mc * crat, disk * rs.moonVis);
        col += k.sunColor * (std::pow(std::max(cm, 0.f), 200.f) * 0.25f * rs.moonVis);
    }
    // sun
    float cs = dot(d, rs.sunDir);
    if (rs.sunVis > 0) {
        float glowAmt = 0.4f + 0.8f * (1.f - smooth(0.f, 0.5f, rs.sunDir.y));
        col += rs.keyCol * (std::pow(std::max(cs, 0.f), 5.f) * 0.2f * glowAmt + std::pow(std::max(cs, 0.f), 80.f) * 0.5f);
        float r = std::cos(rad(1.3f));
        float disk = smooth(r - 0.0002f, r + 0.0001f, cs);
        col += V3(1.f, 0.97f, 0.9f) * (disk * 6.f * rs.sunVis) * mix(k.sunColor, V3(1), 0.5f);
    }
    // clouds
    if (k.cloudCover > 0 && y > 0.003f) {
        float tc = (k.cloudHeight - o.y) / y;
        if (tc > 0) {
            V3 P = o + d * tc;
            float dens = cloudDens(P.x, P.z, k.cloudCover, k.cloudScale, rs.cloudOff);
            if (dens > 0.001f) {
                V3 ld = rs.keyDir;
                float dl = cloudDens(P.x + ld.x * 60.f, P.z + ld.z * 60.f, k.cloudCover, k.cloudScale, rs.cloudOff);
                V3 cc = cloudLight(rs, dens, dl, cs, k.cloudColor);
                float fade = std::exp(-tc * 0.00022f);
                cc = mix(cc, col, 1.f - fade);
                col = mix(col, cc, dens * smooth(0.003f, 0.06f, y));
            }
        }
    }
    return col;
}

// ------------------------------------------------------------------ atmosphere
static V3 atmosphere(const RScene& rs, V3 col, const V3& o, const V3& d, float t) {
    const Sky& k = rs.sc.sky;
    float lightLevel = 0.3f + 0.7f * std::max(rs.sunVis, rs.moonVis * 0.35f);
    if (k.fog > 0) {
        float H = std::max(k.fogHeight, 0.2f);
        float oy = std::max(o.y, 0.f);
        float I;
        if (std::fabs(d.y) < 1e-4f) I = std::exp(-oy / H) * t;
        else {
            float ey = std::max(o.y + d.y * t, 0.f);
            I = std::fabs(H / d.y * (std::exp(-oy / H) - std::exp(-ey / H)));
            if (I > t) I = t;
        }
        float f = 1.f - std::exp(-k.fog * 0.06f * I);
        col = mix(col, k.fogColor * lightLevel, f);
    }
    if (k.haze > 0) {
        float hz = 1.f - std::exp(-t * k.haze * 0.0042f);
        float cs = std::max(dot(d, rs.sunDir), 0.f);
        V3 hc = k.hazeColor * lightLevel + rs.keyCol * (std::pow(cs, 8.f) * 0.45f);
        col = mix(col, hc, hz);
    }
    return col;
}

static V3 skyWithAtmosphere(const RScene& rs, const V3& o, const V3& d) {
    V3 c = skyColor(rs, o, d);
    const Sky& k = rs.sc.sky;
    if (k.fog > 0) {
        float H = std::max(k.fogHeight, 0.2f);
        float oy = std::max(o.y, 0.f);
        float f;
        if (d.y <= 0.001f) f = 1.f - std::exp(-k.fog * 0.06f * std::exp(-oy / H) * 3000.f);
        else f = 1.f - std::exp(-k.fog * 0.06f * (H / d.y) * std::exp(-oy / H));
        float lightLevel = 0.3f + 0.7f * std::max(rs.sunVis, rs.moonVis * 0.35f);
        c = mix(c, k.fogColor * lightLevel, f);
    }
    return c;
}

// ------------------------------------------------------------------ materials
struct Surf {
    V3 albedo, n, emit;
};

static Surf evalMaterial(const Object& ob, const V3& pObj, const V3& nObj, V3 N, float dist) {
    const Material& m = ob.mat;
    Surf s;
    s.n = N;
    s.emit = V3(0);
    bool plane = isInfinitePlane(ob.type);
    V3 q;
    if (plane) q = pObj * (0.06f * m.texScale);
    else if (ob.type == OT_TERRAIN) q = V3(pObj.x * 3.f, pObj.y * 3.f, pObj.z * 3.f) * m.texScale;
    else q = pObj * (1.3f * m.texScale);
    if (ob.type == OT_STONE) q += stoneOffset(ob.seed) * 0.1f;
    V3 col = m.c1;
    switch (m.tex) {
        case TX_STRATA: {
            float w = fbm(q * 0.8f, 3);
            float b = 0.5f + 0.5f * std::sin((q.y * 4.f + w * 2.5f) * PI);
            float b2 = 0.5f + 0.5f * std::sin((q.y * 11.f + w * 4.f) * PI);
            col = mix(m.c1, m.c2, smooth(0.3f, 0.7f, b));
            col = mix(col, m.c3, smooth(0.6f, 0.95f, b2) * 0.6f);
            col *= 0.85f + 0.15f * perlin(q * 8.f);
            break;
        }
        case TX_MARBLE: {
            float v = 0.5f + 0.5f * std::sin(q.x * 2.5f + turbulence(q, 5) * 7.f);
            col = mix(m.c2, m.c1, smooth(0.1f, 0.6f, v));
            col = mix(m.c3, col, smooth(0.0f, 0.09f, v));
            break;
        }
        case TX_GRANITE: {
            float n = 0.5f + 0.5f * fbm(q * 3.f, 4);
            col = mix(m.c2, m.c1, n);
            float sp = perlin(q * 30.f);
            col = mix(col, m.c3, smooth(0.3f, 0.42f, sp));
            col = mix(col, m.c2 * 0.55f, smooth(-0.4f, -0.5f, sp));
            break;
        }
        case TX_ALTITUDE: {
            float h = ob.type == OT_TERRAIN ? pObj.y : (plane ? 0.f : 0.5f + 0.5f * pObj.y);
            float slope = 1.f - N.y;
            float j = fbm(q * 1.5f, 4) * 0.08f;
            float rockAmt = std::max(smooth(0.22f, 0.45f, slope + j * 2.f), smooth(0.3f, 0.55f, h + j) * 0.6f);
            col = mix(m.c1, m.c3, rockAmt);
            float snow = smooth(0.55f, 0.65f, h + j * 1.5f) * (1.f - smooth(0.42f, 0.65f, slope + j));
            col = mix(col, m.c2, snow);
            col *= 0.88f + 0.12f * perlin(q * 12.f);
            break;
        }
        case TX_WOOD: {
            float r = std::sqrt(q.x * q.x + q.z * q.z) * 5.f + fbm(q * 0.7f, 3) * 1.5f;
            float f = fractf(r);
            col = mix(m.c1, m.c2, smooth(0.f, 0.4f, f) * smooth(1.f, 0.6f, f));
            break;
        }
        case TX_CHECKER: {
            V3 c = plane ? V3(pObj.x * 0.1f * m.texScale, 0, pObj.z * 0.1f * m.texScale) : q * 1.5f + V3(1e-3f);
            int par = ((int)std::floor(c.x) + (int)std::floor(c.y) + (int)std::floor(c.z)) & 1;
            col = par ? m.c2 : m.c1;
            break;
        }
        case TX_MOTTLED: {
            float n = fbm(q * 1.5f, 5);
            col = mix(m.c1, m.c2, smooth(-0.15f, 0.35f, n));
            float s2 = fbm(q * 6.f + V3(5.f), 3);
            col = mix(col, m.c3, smooth(0.35f, 0.6f, s2) * 0.5f);
            break;
        }
        case TX_LAVA: {
            float n = fbm(q * 1.2f, 5);
            float cracks = 1.f - std::fabs(n);
            float glow = std::pow(sat(cracks), 12.f);
            col = mix(m.c1, m.c2, sat(0.5f + 0.5f * fbm(q * 3.f, 3)));
            col = mix(col, m.c3, glow);
            s.emit = m.c3 * (glow * m.emit);
            break;
        }
        case TX_WAVES: col = mix(m.c1, m.c2, 0.5f + 0.5f * fbm(q * 0.3f, 3)); break;
        case TX_IMAGE: {
            if (!m.image) {  // picture missing: a loud checker so it is noticed
                V3 c = q * 2.f + V3(1e-3f);
                int par = ((int)std::floor(c.x) + (int)std::floor(c.y) + (int)std::floor(c.z)) & 1;
                col = par ? V3(0.9f, 0.15f, 0.8f) : V3(0.15f, 0.15f, 0.15f);
                break;
            }
            int mp = m.mapping;
            if (mp == TM_AUTO) {
                if (ob.type == OT_TERRAIN || ob.type == OT_DISC) mp = TM_TOP;
                else if (ob.type == OT_SPHERE || ob.type == OT_STONE) mp = TM_SPHERE;
                else if (ob.type == OT_CYLINDER || ob.type == OT_CONE || ob.type == OT_TORUS) mp = TM_CYLINDER;
                else mp = TM_BOX;
            }
            const V3& p = pObj;
            float u, v;
            if (plane) {  // one repeat every 20 units at scale 1
                u = p.x * 0.05f * m.texScale;
                v = p.z * 0.05f * m.texScale;
            } else {
                switch (mp) {
                    case TM_TOP: u = 0.5f + 0.5f * p.x; v = 0.5f + 0.5f * p.z; break;
                    case TM_SPHERE: {
                        float l = len(p);
                        u = 0.5f + std::atan2(p.x, p.z) / (2.f * PI);
                        v = l > 1e-6f ? std::acos(clampf(p.y / l, -1.f, 1.f)) / PI : 0.5f;
                        break;
                    }
                    case TM_CYLINDER:
                        u = 0.5f + std::atan2(p.x, p.z) / (2.f * PI);
                        v = 0.5f - 0.5f * p.y;
                        break;
                    default: {  // box: project along the face's main axis, picture upright
                        float ax = std::fabs(nObj.x), ay = std::fabs(nObj.y), az = std::fabs(nObj.z);
                        if (ax >= ay && ax >= az) { u = 0.5f + 0.5f * (nObj.x > 0 ? -p.z : p.z); v = 0.5f - 0.5f * p.y; }
                        else if (ay >= az) { u = 0.5f + 0.5f * p.x; v = 0.5f + 0.5f * (nObj.y > 0 ? p.z : -p.z); }
                        else { u = 0.5f + 0.5f * (nObj.z > 0 ? p.x : -p.x); v = 0.5f - 0.5f * p.y; }
                        break;
                    }
                }
                u *= m.texScale;
                v *= m.texScale;
            }
            col = m.image->sample(u, v);
            break;
        }
        default: break;
    }
    if (plane && m.tex != TX_SOLID && m.tex != TX_WAVES) {
        V3 avg = (m.tex == TX_IMAGE && m.image) ? m.image->avg : (m.c1 + m.c2) * 0.5f;
        col = mix(col, avg, smooth(120.f, 900.f, dist) * 0.85f);
    }
    if (m.tex != TX_LAVA && m.emit > 0) s.emit = col * m.emit;
    s.albedo = col;

    if (m.bump > 0.001f) {
        float bf = plane ? 1.f : 1.f;
        V3 b = q * 4.f * bf;
        if (m.tex == TX_WAVES) b = V3(q.x * 2.5f, 0.f, q.z * 6.f);
        float fade = plane ? 1.f - smooth(80.f, 600.f, dist) : 1.f;
        if (fade > 0.01f) {
            const float e = 0.02f;
            int oc = 3;
            float f0 = fbm(b, oc);
            V3 g((fbm(b + V3(e, 0, 0), oc) - f0) / e, (fbm(b + V3(0, e, 0), oc) - f0) / e,
                 (fbm(b + V3(0, 0, e), oc) - f0) / e);
            if (m.tex == TX_WAVES) g = V3(g.x * 0.6f, 0, g.z);
            V3 gw = plane ? g : ob.xf.N * g;
            if (plane) gw.y = 0;
            gw = gw - N * dot(gw, N);
            float strength = m.bump * 0.12f * fade;
            s.n = norm(N - gw * strength);
        }
    }
    return s;
}

// ------------------------------------------------------------------ tracing
static V3 trace(const RScene& rs, const Ray& r, int depth, float tBias, Rng& rng);

static float shadowRay(const RScene& rs, V3 o, const V3& L, float maxT) {
    float atten = 1.f;
    const Sky& k = rs.sc.sky;
    for (int i = 0; i < 6; i++) {
        Hit h;
        if (!intersectScene(rs.sc, Ray{o, L}, 1e-3f, maxT, h, true)) break;
        const Object& ob = rs.sc.objs[h.obj];
        float tr = ob.mat.transp;
        if (tr <= 0.01f) return 0.f;
        atten *= tr * 0.85f;
        if (atten < 0.02f) return 0.f;
        o = o + L * (h.t + 0.01f);
        maxT -= h.t;
    }
    // cloud planes and sky clouds shade the ground
    for (auto& ob : rs.sc.objs) {
        if (ob.type != OT_CLOUD || L.y <= 0.01f) continue;
        float tc = (ob.pos.y - o.y) / L.y;
        if (tc <= 0 || tc > maxT) continue;
        V3 P = o + L * tc;
        float d = cloudDens(P.x, P.z, ob.mat.transp, ob.mat.texScale, stoneOffset(ob.seed));
        atten *= 1.f - 0.7f * d;
    }
    if (k.cloudCover > 0 && L.y > 0.02f && maxT > 1e5f) {
        float tc = (k.cloudHeight - o.y) / L.y;
        if (tc > 0) {
            V3 P = o + L * tc;
            atten *= 1.f - 0.65f * cloudDens(P.x, P.z, k.cloudCover, k.cloudScale, rs.cloudOff);
        }
    }
    return atten;
}

static V3 shade(const RScene& rs, const Ray& r, const Hit& h, int depth, float tBias, Rng& rng) {
    const Object& ob = rs.sc.objs[h.obj];
    const Sky& k = rs.sc.sky;
    const Material& m = ob.mat;
    V3 P = r.o + r.d * h.t;
    float dist = std::max(h.t - tBias, 0.f);

    if (ob.type == OT_CLOUD) {
        float dens = cloudDens(P.x, P.z, m.transp, m.texScale, stoneOffset(ob.seed));
        Ray nr{P + r.d * 0.05f, r.d};
        V3 behind = trace(rs, nr, depth + 1, std::max(tBias - h.t, 0.f), rng);
        if (dens < 0.002f) return behind;
        float dl = cloudDens(P.x + rs.keyDir.x * 50.f, P.z + rs.keyDir.z * 50.f, m.transp, m.texScale,
                             stoneOffset(ob.seed));
        V3 cc = cloudLight(rs, dens, dl, dot(r.d, rs.sunDir), mix(m.c2, m.c1, 1.f - dens * 0.4f));
        cc = atmosphere(rs, cc, r.o, r.d, dist);
        return mix(behind, cc, dens);
    }

    V3 Ng = isInfinitePlane(ob.type) ? V3(0, 1, 0) : ob.xf.nToWorld(h.nObj);
    bool backface = dot(Ng, r.d) > 0;
    V3 N = backface ? -Ng : Ng;
    Surf s = evalMaterial(ob, h.pObj, h.nObj, N, dist);
    N = s.n;
    V3 V = -r.d;
    V3 Po = P + Ng * (backface ? -EPS : EPS);

    V3 diff(0), spec(0);
    // key light (sun or moon)
    if (rs.sunVis > 0.001f || rs.moonVis > 0.001f) {
        V3 L = rs.keyDir;
        float ndl = dot(N, L);
        if (ndl > 0) {
            float sh = k.shadows ? shadowRay(rs, Po, L, INF * 0.5f) : 1.f;
            if (sh > 0) {
                diff += rs.keyCol * (ndl * sh);
                V3 Hh = norm(L + V);
                float sp = std::pow(std::max(dot(N, Hh), 0.f), m.shininess);
                spec += rs.keyCol * (sp * sh);
            }
        }
    }
    // radial lights
    for (int li : rs.lights) {
        const Object& lo = rs.sc.objs[li];
        V3 dv = lo.pos - P;
        float dd = len(dv);
        V3 L = dv / dd;
        float ndl = dot(N, L);
        if (ndl <= 0) continue;
        float att = lo.lightPower * 50.f / (dd * dd + 25.f);
        float sh = k.shadows ? shadowRay(rs, Po, L, dd - 0.05f) : 1.f;
        if (sh <= 0) continue;
        V3 lc = lo.lightColor * (att * sh);
        diff += lc * ndl;
        V3 Hh = norm(L + V);
        spec += lc * std::pow(std::max(dot(N, Hh), 0.f), m.shininess);
    }
    // ambient sky light
    V3 skyAmb = mix(k.horizon, k.zenith, 0.4f) * 1.15f;
    V3 gndAmb = k.horizon * 0.35f;
    V3 amb = mix(gndAmb, skyAmb, 0.5f + 0.5f * N.y) * (k.ambient * m.ambient);

    V3 specTint = m.metallic > 0 ? mix(V3(1), s.albedo, m.metallic) : V3(1);
    V3 col = s.albedo * (diff * m.diffuse + amb) + spec * specTint * m.specular + s.emit;

    float cosi = std::max(dot(N, V), 0.f);
    float fres = std::pow(1.f - cosi, 5.f);
    float kr = 0;
    if (m.reflect > 0 || m.transp > 0) kr = std::min(1.f, m.reflect + (1.f - m.reflect) * fres * (m.metallic > 0.5f ? 0.3f : 1.f));
    if (m.reflect <= 0 && m.transp > 0) kr = 0.04f + 0.96f * fres;

    if (m.transp > 0.001f && depth < rs.maxDepth) {
        V3 n = Ng;
        float eta;
        if (!backface) eta = 1.f / m.ior;
        else { eta = m.ior; n = -Ng; }
        V3 T;
        V3 tc;
        if (refract(r.d, n, eta, T)) {
            tc = trace(rs, Ray{P - n * EPS, norm(T)}, depth + 1, 0.f, rng);
            tc *= mix(V3(1), s.albedo, 0.6f);
            if (ob.type == OT_WATER && !backface) tc = mix(tc, s.albedo * 0.8f, 0.35f);
        } else {
            tc = trace(rs, Ray{Po, reflect(r.d, N)}, depth + 1, 0.f, rng);
        }
        col = mix(col, tc, m.transp * (1.f - kr));
    }
    if (kr > 0.002f && depth < rs.maxDepth) {
        V3 R = reflect(r.d, N);
        if (dot(R, Ng * (backface ? -1.f : 1.f)) < 0) R = reflect(r.d, Ng * (backface ? -1.f : 1.f));
        V3 rc = trace(rs, Ray{Po, norm(R)}, depth + 1, 0.f, rng);
        if (m.metallic > 0) rc *= mix(V3(1), s.albedo, m.metallic);
        col = mix(col, rc, kr) + spec * specTint * m.specular * kr * 0.5f;
    }
    return atmosphere(rs, col, r.o, r.d, dist);
}

static V3 trace(const RScene& rs, const Ray& r, int depth, float tBias, Rng& rng) {
    Hit h;
    bool hit = intersectScene(rs.sc, r, 1e-3f, INF, h, false);
    V3 c = hit ? shade(rs, r, h, depth, tBias, rng) : skyWithAtmosphere(rs, r.o, r.d);
    // visible glow of radial lights
    for (int li : rs.lights) {
        const Object& lo = rs.sc.objs[li];
        V3 v = lo.pos - r.o;
        float tp = dot(v, r.d);
        if (tp <= 0 || (hit && tp > h.t)) continue;
        float d2 = dot(v, v) - tp * tp;
        float rad2 = 0.8f * std::max(lo.scl.x, 0.1f);
        float g = std::exp(-d2 / (rad2 * rad2)) * 1.4f + std::exp(-d2 / (rad2 * rad2 * 16.f)) * 0.25f;
        c += lo.lightColor * (g * std::min(lo.lightPower, 4.f));
    }
    return c;
}

V3 renderSample(const RScene& rs, float px, float py, int W, int H, Rng& rng) {
    Ray r = rs.sc.cam.ray(px, py, W, H);
    return trace(rs, r, 0, rs.tBias, rng) * rs.exposure;
}

float frameScaleFor(int outW, int outH, int viewW, int viewH) {
    if (outW <= 0 || outH <= 0 || viewW <= 0 || viewH <= 0) return 1.f;
    float ao = (float)outW / outH, av = (float)viewW / viewH;
    return std::min(1.f, av / ao);
}

uint32_t toPixel(const V3& c) {
    auto tm = [](float x) {
        if (x < 0) return 0.f;
        if (x < 0.82f) return x;
        return 0.82f + 0.18f * (1.f - std::exp(-(x - 0.82f) / 0.18f));
    };
    int r = (int)(tm(c.x) * 255.f + 0.5f), g = (int)(tm(c.y) * 255.f + 0.5f), b = (int)(tm(c.z) * 255.f + 0.5f);
    r = std::min(255, r); g = std::min(255, g); b = std::min(255, b);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

// ------------------------------------------------------------------ progressive renderer
void Renderer::cancel() {
    stop_ = true;
    if (th_.joinable()) th_.join();
    stop_ = false;
    busy_ = false;
}

void Renderer::wait() {
    if (th_.joinable()) th_.join();
    busy_ = false;
}

void Renderer::start(const Scene& sc, int w, int h, bool antialias, int maxBlock, float frameScale) {
    cancel();
    if (w <= 0 || h <= 0) return;
    if (w != W_ || h != H_ || !pix_) {
        pix_.reset(new std::atomic<uint32_t>[(size_t)w * h]);
        for (size_t i = 0; i < (size_t)w * h; i++) pix_[i].store(0xFF202020u, std::memory_order_relaxed);
    }
    W_ = w; H_ = h;
    aa_ = antialias ? std::max(0, std::min(3, sc.render.aa)) : 0;
    maxBlock_ = maxBlock;
    rs_.reset(new RScene());
    rs_->prepare(sc, (float)w / h, frameScale);
    hdr_.assign((size_t)w * h, V3(0));
    passes_ = 0;
    for (int b = maxBlock; b >= 1; b /= 2) passes_++;
    if (aa_) passes_++;
    progress_ = 0;
    pass_ = 0;
    elapsed_ = 0;
    finished_ = false;
    busy_ = true;
    th_ = std::thread([this] { run(); });
}

void Renderer::copyTo(uint32_t* dst) const {
    size_t n = (size_t)W_ * H_;
    for (size_t i = 0; i < n; i++) dst[i] = pix_[i].load(std::memory_order_relaxed);
}

void Renderer::run() {
    auto t0 = std::chrono::steady_clock::now();
    unsigned nth = std::max(1u, std::thread::hardware_concurrency());
    const int W = W_, H = H_;
    const RScene& rs = *rs_;
    int passNo = 0;
    auto runPass = [&](auto&& rowFn, int rows) {
        std::atomic<int> next{0}, done{0};
        std::vector<std::thread> ws;
        for (unsigned i = 0; i < nth; i++)
            ws.emplace_back([&, i] {
                Rng rng(1234u + i * 7919u + passNo * 31u);
                int r;
                while (!stop_ && (r = next.fetch_add(1)) < rows) {
                    rowFn(r, rng);
                    int d = done.fetch_add(1) + 1;
                    progress_ = (passNo + (float)d / rows) / passes_;
                    ver_.fetch_add(1);
                }
            });
        for (auto& t : ws) t.join();
    };

    int prev = 0;
    for (int b = maxBlock_; b >= 1 && !stop_; b /= 2) {
        pass_ = passNo;
        int rows = (H + b - 1) / b;
        runPass(
            [&](int row, Rng& rng) {
                int y = row * b;
                for (int x = 0; x < W; x += b) {
                    if (prev && (x % prev == 0) && (y % prev == 0)) continue;
                    V3 c = renderSample(rs, x + 0.5f, y + 0.5f, W, H, rng);
                    hdr_[(size_t)y * W + x] = c;
                    uint32_t p = toPixel(c);
                    int x1 = std::min(W, x + b), y1 = std::min(H, y + b);
                    for (int yy = y; yy < y1; yy++)
                        for (int xx = x; xx < x1; xx++) pix_[(size_t)yy * W + xx].store(p, std::memory_order_relaxed);
                }
            },
            rows);
        prev = b;
        passNo++;
        elapsed_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    if (aa_ && !stop_) {
        pass_ = passNo;
        static const float off[8][2] = {{0.125f, 0.375f}, {0.375f, 0.875f}, {0.625f, 0.125f}, {0.875f, 0.625f},
                                        {0.0625f, 0.6875f}, {0.3125f, 0.1875f}, {0.5625f, 0.9375f}, {0.8125f, 0.4375f}};
        // level 1: edges only, 4-8 samples; level 2: softer edges too, 8-16; level 3: every pixel, 16
        const float thresh = aa_ == 1 ? 0.045f : (aa_ == 2 ? 0.02f : -1.f);
        const int nLo = aa_ == 1 ? 4 : (aa_ == 2 ? 8 : 16), nHi = aa_ == 1 ? 8 : 16;
        runPass(
            [&](int y, Rng& rng) {
                for (int x = 0; x < W; x++) {
                    const V3& c = hdr_[(size_t)y * W + x];
                    float l = luma(vclamp(c, 0, 1.5f)), md = 0;
                    if (x > 0) md = std::max(md, std::fabs(l - luma(vclamp(hdr_[(size_t)y * W + x - 1], 0, 1.5f))));
                    if (x < W - 1) md = std::max(md, std::fabs(l - luma(vclamp(hdr_[(size_t)y * W + x + 1], 0, 1.5f))));
                    if (y > 0) md = std::max(md, std::fabs(l - luma(vclamp(hdr_[(size_t)(y - 1) * W + x], 0, 1.5f))));
                    if (y < H - 1) md = std::max(md, std::fabs(l - luma(vclamp(hdr_[(size_t)(y + 1) * W + x], 0, 1.5f))));
                    if (md < thresh) continue;
                    int ns = md > 0.2f ? nHi : nLo;
                    V3 acc(0);
                    for (int s = 0; s < ns; s++) {
                        float ox, oy;
                        if (ns <= 8) { ox = off[s][0]; oy = off[s][1]; }
                        else { ox = ((s & 3) + rng.next()) * 0.25f; oy = ((s >> 2) + rng.next()) * 0.25f; }
                        acc += vclamp(renderSample(rs, x + ox, y + oy, W, H, rng), 0, 4.f);
                    }
                    acc = (acc + vclamp(c, 0, 4.f)) / (float)(ns + 1);
                    pix_[(size_t)y * W + x].store(toPixel(acc), std::memory_order_relaxed);
                }
            },
            H);
        passNo++;
    }
    elapsed_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!stop_) { progress_ = 1.f; finished_ = true; }
    ver_.fetch_add(1);
    busy_ = false;
}

std::vector<uint32_t> renderNow(const Scene& sc, int w, int h, bool antialias, float frameScale) {
    Renderer r;
    r.start(sc, w, h, antialias, 1, frameScale);
    r.wait();
    std::vector<uint32_t> out((size_t)w * h);
    r.copyTo(out.data());
    return out;
}
