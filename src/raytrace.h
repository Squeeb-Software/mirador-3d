// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - raytracer and progressive renderer
#pragma once
#include <atomic>
#include <memory>
#include <thread>
#include <vector>
#include "scene.h"

// Prepared, immutable copy of a scene for rendering
struct RScene {
    Scene sc;
    V3 sunDir, moonDir, keyDir, keyCol, moonCol;
    float sunVis = 1, moonVis = 0, tBias = 0;
    V3 cloudOff;
    std::vector<int> lights;
    int maxDepth = 5;
    float exposure = 1.f;
    // frameScale < 1 narrows the vertical field of view so a different output aspect
    // matches the frame drawn in the viewport
    void prepare(const Scene& s, float aspect, float frameScale = 1.f);
};

struct Hit {
    float t = INF;
    int obj = -1;
    V3 nObj, pObj;
};

bool intersectScene(const Scene& sc, const Ray& r, float tmin, float tmax, Hit& h, bool skipClouds);
V3 renderSample(const RScene& rs, float px, float py, int W, int H, Rng& rng);
uint32_t toPixel(const V3& c);
// Approximate surface radius of a stone along a unit direction (for wireframes)
float stoneRadius(const V3& dir, uint32_t seed);

class Renderer {
public:
    Renderer() = default;
    ~Renderer() { cancel(); }
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Starts a progressive render. Passes: block sizes maxBlock..1, then an anti-alias pass at the
    // scene's quality level (sc.render.aa) unless antialias is false.
    void start(const Scene& sc, int w, int h, bool antialias, int maxBlock = 16, float frameScale = 1.f);
    void cancel();
    void wait();
    bool running() const { return busy_.load(); }
    bool hasImage() const { return W_ > 0; }
    int width() const { return W_; }
    int height() const { return H_; }
    uint32_t pixel(int i) const { return pix_[i].load(std::memory_order_relaxed); }
    void copyTo(uint32_t* dst) const;
    unsigned version() const { return ver_.load(); }
    float progress() const { return progress_.load(); }
    double elapsed() const { return elapsed_.load(); }
    int passIndex() const { return pass_.load(); }
    int passCount() const { return passes_; }
    bool finished() const { return finished_.load(); }

private:
    void run();
    std::thread th_;
    std::atomic<bool> stop_{false}, busy_{false}, finished_{false};
    std::atomic<unsigned> ver_{0};
    std::atomic<float> progress_{0};
    std::atomic<double> elapsed_{0};
    std::atomic<int> pass_{0};
    int passes_ = 0;
    std::unique_ptr<RScene> rs_;
    int W_ = 0, H_ = 0, maxBlock_ = 16;
    int aa_ = 1;
    std::vector<V3> hdr_;
    std::unique_ptr<std::atomic<uint32_t>[]> pix_;
};

// Convenience: blocking render to a pixel array (ARGB)
std::vector<uint32_t> renderNow(const Scene& sc, int w, int h, bool antialias, float frameScale = 1.f);
// Field-of-view scale that makes an outW x outH image match a frame inside a viewW x viewH view
float frameScaleFor(int outW, int outH, int viewW, int viewH);
