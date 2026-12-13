// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - loading imported texture pictures
#include "texture.h"
#include <SDL3/SDL.h>
#include <map>
#include <mutex>
#ifdef HAVE_SDL_IMAGE
#include <SDL3_image/SDL_image.h>
#endif

namespace {
std::mutex cacheMtx;
std::map<std::string, std::shared_ptr<const TexImage>> cache;
// Largest side kept; bigger pictures are shrunk so huge photos do not eat memory
constexpr int MAX_SIDE = 4096;

std::string baseName(const std::string& p) {
    size_t k = p.find_last_of('/');
    return k == std::string::npos ? p : p.substr(k + 1);
}
}  // namespace

const char* texImagePatterns() {
#ifdef HAVE_SDL_IMAGE
    return "png;jpg;jpeg;webp;bmp;tga;gif;tif;tiff;qoi";
#else
    return "bmp";
#endif
}

std::shared_ptr<const TexImage> loadTexImage(const std::string& path, std::string& err) {
    {
        std::lock_guard<std::mutex> lk(cacheMtx);
        auto it = cache.find(path);
        if (it != cache.end()) return it->second;
    }
#ifdef HAVE_SDL_IMAGE
    SDL_Surface* src = IMG_Load(path.c_str());
#else
    SDL_Surface* src = SDL_LoadBMP(path.c_str());
#endif
    if (!src) { err = SDL_GetError(); return nullptr; }
    SDL_Surface* s = SDL_ConvertSurface(src, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(src);
    if (!s) { err = SDL_GetError(); return nullptr; }
    if (s->w > MAX_SIDE || s->h > MAX_SIDE) {
        float k = (float)MAX_SIDE / std::max(s->w, s->h);
        int nw = std::max(1, (int)(s->w * k)), nh = std::max(1, (int)(s->h * k));
        SDL_Surface* small = SDL_ScaleSurface(s, nw, nh, SDL_SCALEMODE_LINEAR);
        if (small) { SDL_DestroySurface(s); s = small; }
    }
    auto img = std::make_shared<TexImage>();
    img->w = s->w;
    img->h = s->h;
    img->path = path;
    img->px.resize((size_t)s->w * s->h);
    double ar = 0, ag = 0, ab = 0;
    SDL_LockSurface(s);
    for (int y = 0; y < s->h; y++) {
        const uint32_t* row = (const uint32_t*)((const uint8_t*)s->pixels + (size_t)y * s->pitch);
        for (int x = 0; x < s->w; x++) {
            uint32_t p = row[x] | 0xFF000000u;  // alpha is ignored
            img->px[(size_t)y * s->w + x] = p;
            ar += (p >> 16) & 255; ag += (p >> 8) & 255; ab += p & 255;
        }
    }
    SDL_UnlockSurface(s);
    SDL_DestroySurface(s);
    double n = std::max<size_t>(1, img->px.size()) * 255.0;
    img->avg = V3((float)(ar / n), (float)(ag / n), (float)(ab / n));
    std::lock_guard<std::mutex> lk(cacheMtx);
    cache[path] = img;
    return img;
}

void resolveTextures(Scene& s, const std::string& baseDir, std::vector<std::string>& missing) {
    for (auto& o : s.objs) {
        Material& m = o.mat;
        if (m.imagePath.empty() || (m.image && m.image->path == m.imagePath)) continue;
        std::string err;
        m.image = loadTexImage(m.imagePath, err);
        if (!m.image && !baseDir.empty()) {
            std::string alt = baseDir + "/" + baseName(m.imagePath);
            m.image = loadTexImage(alt, err);
            if (m.image) m.imagePath = alt;
        }
        if (!m.image) missing.push_back(baseName(m.imagePath));
    }
}
