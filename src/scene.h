// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - scene description
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "vmath.h"

enum ObjType {
    OT_WATER, OT_CLOUD, OT_GROUND, OT_TERRAIN, OT_STONE,
    OT_SPHERE, OT_CUBE, OT_CYLINDER, OT_CONE, OT_PYRAMID, OT_TORUS, OT_DISC,
    OT_LIGHT, OT_COUNT
};
const char* objTypeName(int t);
inline bool isInfinitePlane(int t) { return t == OT_WATER || t == OT_CLOUD || t == OT_GROUND; }

enum TexType {
    TX_SOLID, TX_STRATA, TX_MARBLE, TX_GRANITE, TX_ALTITUDE, TX_WOOD,
    TX_CHECKER, TX_MOTTLED, TX_LAVA, TX_WAVES, TX_IMAGE, TX_COUNT
};
const char* texTypeName(int t);

// How an imported picture is wrapped onto an object
enum TexMap { TM_AUTO, TM_BOX, TM_TOP, TM_SPHERE, TM_CYLINDER, TM_COUNT };
const char* texMapName(int m);

// An imported picture (immutable once loaded, shared between scene copies)
struct TexImage {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // ARGB, row 0 at the top
    V3 avg{0.5f, 0.5f, 0.5f};  // average color, used to fade distant ground
    std::string path;
    V3 sample(float u, float v) const;  // bilinear, repeats outside [0,1]
};

struct Material {
    std::string name = "Default";
    V3 c1{0.72f, 0.72f, 0.74f}, c2{0.35f, 0.35f, 0.38f}, c3{0.9f, 0.9f, 0.9f};
    int tex = TX_SOLID;
    float texScale = 1.f;
    float diffuse = 0.85f, ambient = 0.6f, specular = 0.3f, shininess = 40.f;
    float metallic = 0.f, reflect = 0.f, transp = 0.f, ior = 1.45f, bump = 0.f, emit = 0.f;
    // imported picture (tex == TX_IMAGE)
    std::string imagePath;
    std::shared_ptr<const TexImage> image;
    int mapping = TM_AUTO;
};
const std::vector<Material>& materialPresets();

// Terrain height field. Object space: x,z in [-1,1], y = height in [0,1]
struct Heightmap {
    int n = 0;
    std::vector<float> h;    // n*n heights
    std::vector<V3> nrm;     // n*n object-space normals
    std::vector<float> cmax; // (n-1)^2 cell maxima
    int bs = 8, bn = 0;
    float hmax = 1.f;
    std::vector<float> bmax; // coarse block maxima
    void resize(int nn) { n = nn; h.assign((size_t)n * n, 0.f); }
    float get(int i, int j) const { return h[(size_t)j * n + i]; }
    float& at(int i, int j) { return h[(size_t)j * n + i]; }
    float sample(float u, float v) const; // bilinear, u,v in [0,1]
    void rebuild();                       // normals + acceleration data
};
using HeightmapPtr = std::shared_ptr<const Heightmap>;

namespace terrain {
void flat(Heightmap& hm, float v);
void fractal(Heightmap& hm, uint32_t seed);
void mountains(Heightmap& hm, uint32_t seed);
void ridges(Heightmap& hm, uint32_t seed);
void canyon(Heightmap& hm, uint32_t seed);
void volcano(Heightmap& hm, uint32_t seed);
void dunes(Heightmap& hm, uint32_t seed);
void erode(Heightmap& hm, uint32_t seed, int droplets);
void crater(Heightmap& hm, uint32_t seed);
void terraces(Heightmap& hm, int steps);
void smoothen(Heightmap& hm);
void sharpen(Heightmap& hm);
void raise(Heightmap& hm, float amt);
void invert(Heightmap& hm);
void edgeFade(Heightmap& hm);
void addNoise(Heightmap& hm, uint32_t seed);
void normalize(Heightmap& hm);
void resample(Heightmap& hm, int n);
void brush(Heightmap& hm, float u, float v, float radius, float amount);
}  // namespace terrain

struct Object {
    std::string name;
    int type = OT_SPHERE;
    V3 pos, rot, scl{1, 1, 1};
    Material mat;
    HeightmapPtr hm;
    uint32_t seed = 1;
    V3 lightColor{1.f, 0.92f, 0.78f};
    float lightPower = 1.f;
    // derived
    Xform xf;
    V3 bbLo, bbHi;
    void update();
    void objBounds(V3& lo, V3& hi) const;
};

struct Sky {
    std::string name = "Custom";
    float sunAz = 140, sunEl = 38;
    V3 zenith{0.13f, 0.30f, 0.68f}, horizon{0.66f, 0.77f, 0.92f}, sunColor{1.f, 0.95f, 0.85f};
    V3 hazeColor{0.74f, 0.80f, 0.88f}, fogColor{0.82f, 0.84f, 0.86f}, cloudColor{1.f, 1.f, 1.f};
    float sunPower = 1.1f, ambient = 0.45f, haze = 0.25f, fog = 0.f, fogHeight = 8.f;
    float cloudCover = 0.35f, cloudHeight = 380.f, cloudScale = 1.f, stars = 0.f;
    bool shadows = true;
    V3 sunDir() const {
        float e = rad(sunEl), a = rad(sunAz);
        return norm(V3(std::cos(e) * std::sin(a), std::sin(e), std::cos(e) * std::cos(a)));
    }
};
const std::vector<Sky>& skyPresets();

enum ViewMode { VIEW_CAMERA, VIEW_TOP, VIEW_FRONT, VIEW_SIDE };

struct Camera {
    V3 target{0, 8, -30};
    float yaw = 12, pitch = 6, dist = 75, fov = 55;
    int view = VIEW_CAMERA;
    float ortho = 70; // half height (world units) for orthographic views
    // derived
    V3 pos, fwd, right, up;
    float tanH = 0.5f, aspect = 1.6f;
    bool isOrtho() const { return view != VIEW_CAMERA; }
    void update(float aspect);
    Ray ray(float px, float py, int W, int H) const;
    V3 toCam(const V3& p) const {
        V3 v = p - pos;
        return {dot(v, right), dot(v, up), dot(v, fwd)};
    }
    void camToScreen(const V3& c, float W, float H, float& sx, float& sy) const;
};

// Output image and quality settings (saved with the scene)
struct RenderOpts {
    int width = 1920, height = 1080;  // size of "Render to File" images
    int aa = 1;                       // anti-aliasing: 0 off, 1 normal, 2 fine, 3 super
    int depth = 5;                    // reflection / refraction bounces
    bool shadows = true;
    float exposure = 1.f;
    bool frame = true;                // show the output frame in the viewport
    void clampAll();
};

struct Scene {
    std::vector<Object> objs;
    Sky sky;
    Camera cam;
    RenderOpts render;
    void updateAll() { for (auto& o : objs) o.update(); }
};

Object makeObject(int type, uint32_t seed);
Scene defaultScene();
Scene emptyScene();
bool saveScene(const Scene& s, const std::string& path);
bool loadScene(Scene& s, const std::string& path, std::string& err);
