// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - software 2D drawing for the interface
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "vmath.h"

inline uint32_t RGB(int r, int g, int b) {
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}
inline int CR(uint32_t c) { return (c >> 16) & 255; }
inline int CG(uint32_t c) { return (c >> 8) & 255; }
inline int CB(uint32_t c) { return c & 255; }
inline uint32_t fromV3(const V3& c) { return RGB((int)(c.x * 255 + .5f), (int)(c.y * 255 + .5f), (int)(c.z * 255 + .5f)); }
inline V3 toV3(uint32_t c) { return V3(CR(c) / 255.f, CG(c) / 255.f, CB(c) / 255.f); }
inline uint32_t lerpc(uint32_t a, uint32_t b, float t) {
    return RGB((int)mixf((float)CR(a), (float)CR(b), t), (int)mixf((float)CG(a), (float)CG(b), t),
               (int)mixf((float)CB(a), (float)CB(b), t));
}
inline uint32_t shadec(uint32_t c, float k) { return RGB((int)(CR(c) * k), (int)(CG(c) * k), (int)(CB(c) * k)); }

struct Img {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    Img() = default;
    Img(int W, int H, uint32_t c = 0xFF000000u) : w(W), h(H), px((size_t)W * H, c) {}
};

struct TextCmd {
    float x, y;
    std::string s;
    uint32_t col;
    float scale;
};

class Gfx {
public:
    int W, H;
    std::vector<uint32_t> fb;
    std::vector<TextCmd> texts;
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;

    Gfx(int w, int h) : W(w), H(h), fb((size_t)w * h, 0xFF000000u) { noclip(); }
    void clip(int x, int y, int w, int h) {
        cx0 = std::max(0, x); cy0 = std::max(0, y);
        cx1 = std::min(W, x + w); cy1 = std::min(H, y + h);
    }
    void noclip() { cx0 = 0; cy0 = 0; cx1 = W; cy1 = H; }

    inline void put(int x, int y, uint32_t c) {
        if (x >= cx0 && y >= cy0 && x < cx1 && y < cy1) fb[(size_t)y * W + x] = c;
    }
    inline void blendPx(int x, int y, uint32_t c, float a) {
        if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1 || a <= 0) return;
        uint32_t& d = fb[(size_t)y * W + x];
        if (a >= 1) { d = c; return; }
        d = lerpc(d, c, a);
    }

    void fill(int x, int y, int w, int h, uint32_t c);
    void blend(int x, int y, int w, int h, uint32_t c, float a);
    void vgrad(int x, int y, int w, int h, uint32_t top, uint32_t bot);
    void rect(int x, int y, int w, int h, uint32_t c);
    void bevel(int x, int y, int w, int h, uint32_t hi, uint32_t lo, int t = 1);
    void inset(int x, int y, int w, int h, uint32_t bg);
    void metalPanel(int x, int y, int w, int h);
    void line(float x0, float y0, float x1, float y1, uint32_t c, float a = 1.f);
    void disk(float cx, float cy, float r, uint32_t c, float a = 1.f);
    void ring(float cx, float cy, float r, float th, uint32_t c, float a = 1.f);
    void roundRect(float x, float y, float w, float h, float r, uint32_t top, uint32_t bot, float a = 1.f);
    void sphere(float cx, float cy, float r, const V3& base, int style); // 0 glossy, 1 chrome
    void blit(const Img& im, int x, int y, float dim = 1.f);
    void blitScaled(const Img& im, int x, int y, int w, int h);

    void text(float x, float y, const std::string& s, uint32_t c, float scale = 1.f) {
        texts.push_back({x, y, s, c, scale});
    }
    void textShadow(float x, float y, const std::string& s, uint32_t c, float scale = 1.f) {
        texts.push_back({x + 1, y + 1, s, 0xFF0C0B0A, scale});
        texts.push_back({x, y, s, c, scale});
    }
    void textEmboss(float x, float y, const std::string& s, uint32_t c, float scale = 1.f) {
        texts.push_back({x - 1, y - 1, s, 0xFFB8B2A6, scale});
        texts.push_back({x + 1, y + 1, s, 0xFF0C0B0A, scale});
        texts.push_back({x, y, s, c, scale});
    }
    void textCenter(float cx, float y, const std::string& s, uint32_t c, float scale = 1.f, bool shadow = true) {
        float x = cx - textW(s, scale) * 0.5f;
        if (shadow) textShadow(x, y, s, c, scale);
        else text(x, y, s, c, scale);
    }
    static float textW(const std::string& s, float scale = 1.f) { return (float)s.size() * 8.f * scale; }
};

Img makeStoneTexture(int w, int h);
