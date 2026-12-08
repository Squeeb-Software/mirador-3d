// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - software 2D drawing
#include "gfx.h"
#include "noise.h"

void Gfx::fill(int x, int y, int w, int h, uint32_t c) {
    int x0 = std::max(x, cx0), y0 = std::max(y, cy0), x1 = std::min(x + w, cx1), y1 = std::min(y + h, cy1);
    for (int j = y0; j < y1; j++) {
        uint32_t* row = &fb[(size_t)j * W];
        for (int i = x0; i < x1; i++) row[i] = c;
    }
}

void Gfx::blend(int x, int y, int w, int h, uint32_t c, float a) {
    int x0 = std::max(x, cx0), y0 = std::max(y, cy0), x1 = std::min(x + w, cx1), y1 = std::min(y + h, cy1);
    int ia = (int)(a * 256), r = CR(c), g = CG(c), b = CB(c);
    for (int j = y0; j < y1; j++) {
        uint32_t* row = &fb[(size_t)j * W];
        for (int i = x0; i < x1; i++) {
            uint32_t d = row[i];
            int dr = CR(d), dg = CG(d), db = CB(d);
            row[i] = 0xFF000000u | ((dr + (((r - dr) * ia) >> 8)) << 16) | ((dg + (((g - dg) * ia) >> 8)) << 8) |
                     (db + (((b - db) * ia) >> 8));
        }
    }
}

void Gfx::vgrad(int x, int y, int w, int h, uint32_t top, uint32_t bot) {
    for (int j = 0; j < h; j++) fill(x, y + j, w, 1, lerpc(top, bot, h > 1 ? (float)j / (h - 1) : 0.f));
}

void Gfx::rect(int x, int y, int w, int h, uint32_t c) {
    fill(x, y, w, 1, c);
    fill(x, y + h - 1, w, 1, c);
    fill(x, y, 1, h, c);
    fill(x + w - 1, y, 1, h, c);
}

void Gfx::bevel(int x, int y, int w, int h, uint32_t hi, uint32_t lo, int t) {
    for (int i = 0; i < t; i++) {
        fill(x + i, y + i, w - 2 * i, 1, hi);
        fill(x + i, y + i, 1, h - 2 * i, hi);
        fill(x + i, y + h - 1 - i, w - 2 * i, 1, lo);
        fill(x + w - 1 - i, y + i, 1, h - 2 * i, lo);
    }
}

void Gfx::inset(int x, int y, int w, int h, uint32_t bg) {
    fill(x, y, w, h, bg);
    bevel(x - 1, y - 1, w + 2, h + 2, RGB(16, 15, 14), RGB(128, 124, 116));
}

void Gfx::metalPanel(int x, int y, int w, int h) {
    int x0 = std::max(x, cx0), y0 = std::max(y, cy0), x1 = std::min(x + w, cx1), y1 = std::min(y + h, cy1);
    for (int j = y0; j < y1; j++) {
        float t = (float)(j - y) / std::max(1, h - 1);
        for (int i = x0; i < x1; i++) {
            uint32_t hsh = hashu((uint32_t)(j * 7919 + (i / 3) * 31));
            float brushed = ((hsh & 255) / 255.f - 0.5f) * 10.f;
            float base = mixf(98.f, 70.f, t) + brushed;
            fb[(size_t)j * W + i] = RGB((int)(base + 4), (int)(base + 2), (int)base);
        }
    }
    bevel(x, y, w, h, RGB(170, 165, 156), RGB(30, 29, 27));
}

static bool clipLine(float& x0, float& y0, float& x1, float& y1, float xmin, float ymin, float xmax, float ymax) {
    float t0 = 0, t1 = 1, dx = x1 - x0, dy = y1 - y0;
    float p[4] = {-dx, dx, -dy, dy}, q[4] = {x0 - xmin, xmax - x0, y0 - ymin, ymax - y0};
    for (int i = 0; i < 4; i++) {
        if (std::fabs(p[i]) < 1e-9f) {
            if (q[i] < 0) return false;
        } else {
            float r = q[i] / p[i];
            if (p[i] < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
            else { if (r < t0) return false; if (r < t1) t1 = r; }
        }
    }
    float nx0 = x0 + t0 * dx, ny0 = y0 + t0 * dy, nx1 = x0 + t1 * dx, ny1 = y0 + t1 * dy;
    x0 = nx0; y0 = ny0; x1 = nx1; y1 = ny1;
    return true;
}

void Gfx::line(float x0, float y0, float x1, float y1, uint32_t c, float a) {
    if (!clipLine(x0, y0, x1, y1, cx0 - 1.f, cy0 - 1.f, cx1 + 1.f, cy1 + 1.f)) return;
    bool steep = std::fabs(y1 - y0) > std::fabs(x1 - x0);
    if (steep) { std::swap(x0, y0); std::swap(x1, y1); }
    if (x0 > x1) { std::swap(x0, x1); std::swap(y0, y1); }
    float dx = x1 - x0, dy = y1 - y0;
    float grad = dx < 1e-6f ? 1.f : dy / dx;
    int xs = (int)std::floor(x0 + 0.5f), xe = (int)std::floor(x1 + 0.5f);
    float y = y0 + grad * (xs - x0);
    for (int x = xs; x <= xe; x++) {
        int iy = (int)std::floor(y);
        float f = y - iy;
        if (steep) {
            blendPx(iy, x, c, a * (1 - f));
            blendPx(iy + 1, x, c, a * f);
        } else {
            blendPx(x, iy, c, a * (1 - f));
            blendPx(x, iy + 1, c, a * f);
        }
        y += grad;
    }
}

void Gfx::disk(float cx, float cy, float r, uint32_t c, float a) {
    int x0 = (int)(cx - r - 1), x1 = (int)(cx + r + 2), y0 = (int)(cy - r - 1), y1 = (int)(cy + r + 2);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float d = std::sqrt((x + .5f - cx) * (x + .5f - cx) + (y + .5f - cy) * (y + .5f - cy));
            float cov = clampf(r - d + 0.5f, 0, 1);
            if (cov > 0) blendPx(x, y, c, cov * a);
        }
}

void Gfx::ring(float cx, float cy, float r, float th, uint32_t c, float a) {
    int x0 = (int)(cx - r - th - 1), x1 = (int)(cx + r + th + 2), y0 = (int)(cy - r - th - 1), y1 = (int)(cy + r + th + 2);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float d = std::sqrt((x + .5f - cx) * (x + .5f - cx) + (y + .5f - cy) * (y + .5f - cy));
            float cov = clampf(th * 0.5f - std::fabs(d - r) + 0.5f, 0, 1);
            if (cov > 0) blendPx(x, y, c, cov * a);
        }
}

void Gfx::roundRect(float x, float y, float w, float h, float r, uint32_t top, uint32_t bot, float a) {
    r = std::min(r, std::min(w, h) * 0.5f);
    int X0 = (int)std::floor(x), Y0 = (int)std::floor(y), X1 = (int)std::ceil(x + w), Y1 = (int)std::ceil(y + h);
    for (int j = Y0; j < Y1; j++) {
        uint32_t c = lerpc(top, bot, sat((j + 0.5f - y) / h));
        for (int i = X0; i < X1; i++) {
            float px = i + 0.5f, py = j + 0.5f;
            float qx = std::max(std::fabs(px - (x + w * 0.5f)) - (w * 0.5f - r), 0.f);
            float qy = std::max(std::fabs(py - (y + h * 0.5f)) - (h * 0.5f - r), 0.f);
            float d = std::sqrt(qx * qx + qy * qy) - r;
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) blendPx(i, j, c, cov * a);
        }
    }
}

void Gfx::sphere(float cx, float cy, float r, const V3& base, int style) {
    int x0 = (int)(cx - r - 1), x1 = (int)(cx + r + 2), y0 = (int)(cy - r - 1), y1 = (int)(cy + r + 2);
    V3 L = norm(V3(-0.45f, 0.62f, 0.65f));
    V3 Hh = norm(L + V3(0, 0, 1));
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float dx = (x + .5f - cx) / r, dy = (y + .5f - cy) / r;
            float d2 = dx * dx + dy * dy;
            float cov = clampf(r - std::sqrt(d2) * r + 0.5f, 0, 1);
            if (cov <= 0) continue;
            float nz = std::sqrt(std::max(0.f, 1.f - d2));
            V3 N(dx, -dy, nz);
            V3 col;
            float spec = std::pow(std::max(dot(N, Hh), 0.f), 60.f);
            if (style == 1) {
                V3 R = N * (2.f * nz) - V3(0, 0, 1);
                V3 env;
                if (R.y > 0.02f) env = mix(V3(0.62f, 0.7f, 0.82f), V3(0.2f, 0.32f, 0.6f), std::pow(R.y, 0.6f));
                else if (R.y > -0.03f) env = V3(0.85f, 0.85f, 0.82f);
                else env = mix(V3(0.38f, 0.32f, 0.26f), V3(0.12f, 0.1f, 0.09f), std::min(1.f, -R.y * 1.6f));
                col = env * base + V3(spec * 1.2f);
                col = col * (0.75f + 0.25f * nz);
            } else {
                float diff = std::max(dot(N, L), 0.f);
                col = base * (0.16f + 0.84f * diff) + V3(spec * 0.85f) + base * (0.35f * std::pow(1.f - nz, 3.f));
            }
            blendPx(x, y, fromV3(vclamp(col, 0, 1)), cov);
        }
}

void Gfx::blit(const Img& im, int x, int y, float dim) {
    for (int j = 0; j < im.h; j++) {
        int yy = y + j;
        if (yy < cy0 || yy >= cy1) continue;
        for (int i = 0; i < im.w; i++) {
            int xx = x + i;
            if (xx < cx0 || xx >= cx1) continue;
            uint32_t c = im.px[(size_t)j * im.w + i];
            fb[(size_t)yy * W + xx] = dim == 1.f ? c : shadec(c, dim);
        }
    }
}

void Gfx::blitScaled(const Img& im, int x, int y, int w, int h) {
    if (im.w == 0 || im.h == 0) return;
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < cy0 || yy >= cy1) continue;
        int sy = std::min(im.h - 1, j * im.h / h);
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if (xx < cx0 || xx >= cx1) continue;
            int sx = std::min(im.w - 1, i * im.w / w);
            fb[(size_t)yy * W + xx] = im.px[(size_t)sy * im.w + sx];
        }
    }
}

Img makeStoneTexture(int w, int h) {
    Img im(w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            V3 p(x * 0.012f, y * 0.012f, 0.5f);
            float n = fbm(p, 5) * 0.5f + 0.5f;
            float veins = std::pow(1.f - std::fabs(fbm(p * 2.f + V3(3.f), 4)), 14.f);
            float speck = (hashu((uint32_t)(y * w + x) * 2654435761u) & 255) / 255.f;
            float v = 40.f + n * 18.f + veins * 14.f + (speck - 0.5f) * 9.f;
            im.px[(size_t)y * w + x] = RGB((int)(v + 3), (int)(v + 1), (int)(v - 2));
        }
    return im;
}
