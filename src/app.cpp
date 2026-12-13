// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - application, interface and main loop
#ifndef MIRADOR_VERSION
#define MIRADOR_VERSION "dev"
#endif
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include "gfx.h"
#include "noise.h"
#include "png.h"
#include "raytrace.h"
#include "texture.h"

static const int SW = 1280, SH = 800;
static const int VX = 162, VY = 108, VW = 1110, VH = 656;
static const int PX = 162, PY = 28, PW = 1110, PH = 76;
static const int NW = 144, NH = 85;

namespace C {
const uint32_t TEXT = 0xFFE2DAC8, DIM = 0xFF9A9284, HI = 0xFFFFE096, SEL = 0xFFEB4834, DARK = 0xFF161514,
               ACCENT = 0xFF6EA0DC;
}

static uintptr_t ID(const char* s, int i = 0) {
    uint64_t h = 1469598103934665603ULL;
    for (; *s; s++) { h ^= (uint8_t)*s; h *= 1099511628211ULL; }
    h ^= (uint64_t)(i + 1) * 0x9E3779B97F4A7C15ULL;
    return (uintptr_t)h;
}

static V3 hsv2rgb(float h, float s, float v) {
    h = fractf(h) * 6.f;
    int i = (int)h;
    float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) {
        case 0: return {v, t, p};
        case 1: return {q, v, p};
        case 2: return {p, v, t};
        case 3: return {p, q, v};
        case 4: return {t, p, v};
        default: return {v, p, q};
    }
}
static void rgb2hsv(const V3& c, float& h, float& s, float& v) {
    float mx = std::max(c.x, std::max(c.y, c.z)), mn = std::min(c.x, std::min(c.y, c.z));
    v = mx;
    float d = mx - mn;
    s = mx > 0 ? d / mx : 0;
    if (d < 1e-6f) { h = 0; return; }
    if (mx == c.x) h = (c.y - c.z) / d + (c.y < c.z ? 6 : 0);
    else if (mx == c.y) h = (c.z - c.x) / d + 2;
    else h = (c.x - c.y) / d + 4;
    h /= 6.f;
}

struct UIState {
    float mx = 0, my = 0, pmx = 0, pmy = 0;
    bool down[4] = {}, pressed[4] = {}, released[4] = {};
    float wheel = 0;
    bool dbl = false;
    uintptr_t active = 0;
    bool enabled = true;
    std::string hint;
    bool in(float x, float y, float w, float h) const { return mx >= x && my >= y && mx < x + w && my < y + h; }
};

// ------------------------------------------------------------------ helper scenes for thumbnails
static Sky studioSky(bool light) {
    Sky k;
    k.name = "Studio";
    k.zenith = light ? V3(0.25f, 0.3f, 0.42f) : V3(0.15f, 0.16f, 0.19f);
    k.horizon = light ? V3(0.62f, 0.64f, 0.68f) : V3(0.36f, 0.37f, 0.4f);
    k.hazeColor = k.horizon;
    k.haze = 0; k.cloudCover = 0; k.sunAz = 40; k.sunEl = 38; k.ambient = 0.6f; k.sunPower = 1.15f;
    return k;
}

static Material iconMaterial() {
    Material m;
    m.name = "Icon";
    m.c1 = {0.72f, 0.74f, 0.79f};
    m.specular = 0.9f; m.shininess = 60; m.reflect = 0.28f; m.metallic = 0.5f; m.diffuse = 0.85f; m.ambient = 0.8f;
    return m;
}

static Scene materialScene(const Material& m) {
    Scene s;
    s.sky = studioSky(true);
    Object sp = makeObject(OT_SPHERE, 1);
    sp.pos = {0, 0, 0}; sp.scl = V3(1); sp.mat = m; sp.update();
    s.objs.push_back(sp);
    Object fl = makeObject(OT_GROUND, 1);
    fl.pos = {0, -1, 0};
    fl.mat = materialPresets()[12];
    fl.mat.c1 = {0.58f, 0.58f, 0.6f}; fl.mat.c2 = {0.28f, 0.28f, 0.3f}; fl.mat.texScale = 6; fl.mat.reflect = 0.05f;
    fl.update();
    s.objs.push_back(fl);
    s.cam.target = {0, -0.1f, 0}; s.cam.dist = 3.5f; s.cam.fov = 40; s.cam.pitch = 14; s.cam.yaw = 25;
    return s;
}

static Img toImg(const std::vector<uint32_t>& px, int w, int h) {
    Img im(w, h);
    im.px = px;
    return im;
}

static Img renderIcon(int type) {
    Scene s;
    s.sky = studioSky(false);
    Object o = makeObject(type, 5);
    Material im = iconMaterial();
    s.cam.target = {0, 0, 0}; s.cam.dist = 4.6f; s.cam.fov = 42; s.cam.pitch = 24; s.cam.yaw = 30;
    o.pos = {0, 0, 0};
    switch (type) {
        case OT_WATER: s.cam.pitch = 16; o.pos.y = -0.3f; break;
        case OT_GROUND:
            o.mat = materialPresets()[12];
            o.mat.c1 = {0.75f, 0.76f, 0.8f}; o.mat.c2 = {0.3f, 0.31f, 0.34f}; o.mat.texScale = 3;
            s.cam.pitch = 16; o.pos.y = -0.3f;
            break;
        case OT_CLOUD:
            o.mat.transp = 0.62f; o.mat.texScale = 55; o.pos.y = 0.6f; s.cam.pitch = -10;
            s.sky.zenith = {0.1f, 0.2f, 0.45f}; s.sky.horizon = {0.4f, 0.5f, 0.65f};
            break;
        case OT_TERRAIN: o.scl = {1.7f, 1.0f, 1.7f}; o.pos.y = -0.6f; o.mat = im; o.mat.reflect = 0.1f; break;
        case OT_STONE: o.scl = V3(1.05f); o.mat = im; o.mat.reflect = 0.1f; break;
        case OT_LIGHT: o.scl = V3(1.2f); o.lightPower = 2.f; break;
        case OT_DISC: o.scl = V3(1.4f); o.rot = {0, 0, 0}; o.mat = im; s.cam.pitch = 32; break;
        case OT_TORUS: o.scl = V3(1.15f); o.rot = {20, 0, 0}; o.mat = im; break;
        case OT_CUBE: o.scl = V3(0.92f); o.rot = {0, 15, 0}; o.mat = im; break;
        default: o.scl = V3(1); o.mat = im; break;
    }
    o.update();
    s.objs.push_back(o);
    return toImg(renderNow(s, 60, 60, true), 60, 60);
}

static Scene skyThumbScene(const Sky& k) {
    Scene s;
    s.sky = k;
    Object w = makeObject(OT_WATER, 1);
    w.update();
    s.objs.push_back(w);
    s.cam.target = {0, 4, -20}; s.cam.dist = 20; s.cam.pitch = -2; s.cam.yaw = 0; s.cam.fov = 70;
    s.cam.yaw = 180.f + k.sunAz;   // look toward the sun to show its colors
    return s;
}

// ------------------------------------------------------------------ application
struct FileReq;

class App {
public:
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* tex = nullptr;
    Gfx g{SW, SH};
    Img stone;
    Scene scene;
    int sel = -1;
    unsigned rev = 1;
    std::vector<Scene> undoS, redoS;

    Renderer mainR, nanoR, matR, terR, fileR;
    bool fileActive = false;
    std::string filePath;
    int fileW = 0, fileH = 0;
    RenderOpts roBackup;
    Img mainImg{VW, VH}, nanoImg{NW, NH}, matImg{220, 220}, terImg{220, 165};
    unsigned mainVer = ~0u, nanoVer = ~0u, matVer = ~0u, terVer = ~0u;
    bool mainHas = false;
    unsigned mainRev = 0, nanoRev = 0;
    uint64_t nanoT = 0, terT = 0;

    int palette = 0, editMode = 0;
    int lastAA = 1;
    // rotation rings (Rotate mode): 0 X, 1 Y, 2 Z
    int ringHover = -1, ringActive = -1;
    float ringPhi = 0, ringTotal = 0;
    M3 ringR0 = M3::ident();
    bool wireOver = false, ghost = false, showHelp = false, keysMenu = false, running = true;
    UIState ui;
    std::vector<Img> icons, matThumbs, skyThumbs;
    Img selThumb{60, 60};
    int selThumbObj = -2;
    unsigned selThumbRev = 0;

    int vpButton = 0;
    bool vpDrag = false, dragUndo = false;

    enum { DLG_NONE, DLG_MAT, DLG_TER, DLG_ATTR, DLG_RENDER };
    int dlg = DLG_NONE, dObj = -1;
    Material dMat;
    unsigned dMatRev = 1, dMatRendered = 0;
    std::shared_ptr<Heightmap> tWork;
    float tHeight = 10;
    uint32_t tSeed = 100;
    unsigned tRev = 1, tRendered = 0;
    float tYaw = 30, tBrushSize = 0.08f, tBrushStr = 0.5f;
    Img tMap;
    bool tMapDirty = true;
    bool editingName = false;
    std::string nameBuf;

    bool pk = false;
    V3* pkT = nullptr;
    float pkH = 0, pkS = 0, pkV = 1;
    int pkX = 0, pkY = 0;
    std::function<void()> pkChanged;

    int listScroll = 0;
    std::string statusMsg;
    uint64_t statusT = 0;
    std::string scenePath;
    std::mutex fmtx;
    std::vector<std::pair<int, std::string>> fileResults;

    // screenshot automation (for testing / docs)
    std::string shotPath;
    int shotFrames = 0;
    bool shotWaitRender = false;

    // ------------------------------------------------------------ basics
    void setStatus(const std::string& s) { statusMsg = s; statusT = SDL_GetTicks(); }
    void dirty() { rev++; }
    void pushUndo() {
        undoS.push_back(scene);
        if (undoS.size() > 40) undoS.erase(undoS.begin());
        redoS.clear();
    }
    void undo() {
        if (undoS.empty()) { setStatus("Nothing to undo"); return; }
        redoS.push_back(scene);
        RenderOpts ro = scene.render;
        scene = undoS.back();
        scene.render = ro;  // render settings are not part of the edit history
        undoS.pop_back();
        if (sel >= (int)scene.objs.size()) sel = -1;
        dirty();
        setStatus("Undo");
    }
    void redo() {
        if (redoS.empty()) { setStatus("Nothing to redo"); return; }
        undoS.push_back(scene);
        RenderOpts ro = scene.render;
        scene = redoS.back();
        scene.render = ro;
        redoS.pop_back();
        if (sel >= (int)scene.objs.size()) sel = -1;
        dirty();
        setStatus("Redo");
    }
    bool hasSel() const { return sel >= 0 && sel < (int)scene.objs.size(); }
    Object* selObj() { return hasSel() ? &scene.objs[sel] : nullptr; }

    // ------------------------------------------------------------ widgets
    bool hover(float x, float y, float w, float h) { return ui.enabled && ui.in(x, y, w, h); }
    bool behave(uintptr_t id, float x, float y, float w, float h, const char* hint) {
        bool over = hover(x, y, w, h);
        if (over && hint) ui.hint = hint;
        if (over && ui.pressed[1]) ui.active = id;
        return ui.active == id && ui.released[1] && over;
    }
    bool pill(const char* label, float x, float y, float w, float h, bool on = false, const char* hint = nullptr,
              bool enabled = true) {
        uintptr_t id = ID(label, (int)x * 7 + (int)y * 131);
        bool clicked = behave(id, x, y, w, h, hint);
        bool over = hover(x, y, w, h);
        bool down = ui.active == id && ui.down[1] && over;
        uint32_t top, bot;
        if (on) { top = RGB(126, 170, 222); bot = RGB(38, 70, 120); }
        else { top = RGB(136, 131, 122); bot = RGB(66, 63, 58); }
        if (!enabled) { top = shadec(top, 0.7f); bot = shadec(bot, 0.7f); }
        if (over && !down) { top = lerpc(top, 0xFFFFFFFF, 0.18f); bot = lerpc(bot, 0xFFFFFFFF, 0.08f); }
        if (down) std::swap(top, bot);
        g.roundRect(x, y, w, h, h * 0.5f, RGB(18, 17, 16), RGB(18, 17, 16));
        g.roundRect(x + 1, y + 1, w - 2, h - 2, (h - 2) * 0.5f, top, bot);
        g.roundRect(x + h * 0.4f, y + 2, w - h * 0.8f, 1, 0.5f, 0xFFFFFFFF, 0xFFFFFFFF, 0.25f);
        g.textCenter(x + w * 0.5f, y + (h - 8) * 0.5f, label,
                     !enabled ? C::DIM : (on ? 0xFFFFFFFF : C::TEXT));
        return clicked && enabled;
    }
    bool tile(uintptr_t id, const Img& im, float x, float y, const char* hint, bool selected = false) {
        int w = im.w + 4, h = im.h + 4;
        bool clicked = behave(id, x, y, w, h, hint);
        bool over = hover(x, y, w, h);
        bool down = ui.active == id && ui.down[1] && over;
        g.fill((int)x, (int)y, w, h, C::DARK);
        if (down) g.bevel((int)x, (int)y, w, h, RGB(20, 19, 18), RGB(170, 165, 156), 2);
        else g.bevel((int)x, (int)y, w, h, RGB(170, 165, 156), RGB(20, 19, 18), 2);
        g.blit(im, (int)x + 2, (int)y + 2, over ? 1.f : 0.86f);
        if (selected) g.rect((int)x - 2, (int)y - 2, w + 4, h + 4, C::HI);
        else if (over) g.rect((int)x - 1, (int)y - 1, w + 2, h + 2, RGB(140, 180, 230));
        return clicked;
    }
    bool wheel(const char* label, float x, float y, float w, float* v, float lo, float hi, const char* hint,
               const char* fmt = "%.2f") {
        uintptr_t id = ID(label, (int)x * 3 + (int)y * 977);
        float wy = y + 10, wh = 12;
        bool over = hover(x, y, w, wh + 10);
        if (over && hint) ui.hint = hint;
        if (over && ui.pressed[1]) ui.active = id;
        bool changed = false;
        bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        if (ui.active == id && ui.down[1]) {
            float dx = ui.mx - ui.pmx;
            if (dx != 0) {
                float k = (hi - lo) / (w * 2.2f) * (shift ? 0.1f : 1.f);
                *v = clampf(*v + dx * k, lo, hi);
                changed = true;
            }
        }
        if (over && ui.wheel != 0) {
            *v = clampf(*v + ui.wheel * (hi - lo) * (shift ? 0.005f : 0.025f), lo, hi);
            changed = true;
        }
        g.textShadow(x, y, label, C::DIM);
        char buf[32];
        std::snprintf(buf, sizeof buf, fmt, *v);
        g.textShadow(x + w - Gfx::textW(buf), y, buf, (ui.active == id) ? C::HI : C::TEXT);
        g.inset((int)x, (int)wy, (int)w, (int)wh, C::DARK);
        float frac = (*v - lo) / (hi - lo);
        float phase = frac * 90.f;
        for (int j = 0; j < (int)wh; j++) {
            float k = std::sin(PI * (j + 0.5f) / wh);
            for (int i = 0; i < (int)w; i++) {
                float s = fractf((i + phase) / 5.f);
                float base = s < 0.4f ? 70.f : 165.f;
                float c = base * (0.25f + 0.75f * k);
                g.put((int)x + i, (int)wy + j, RGB((int)c, (int)(c * 0.98f), (int)(c * 0.94f)));
            }
        }
        g.fill((int)x, (int)(wy + wh - 2), (int)(w * frac), 2, C::ACCENT);
        return changed;
    }
    void swatch(const char* label, float x, float y, float w, float h, V3* c, std::function<void()> onChange,
                const char* hint) {
        uintptr_t id = ID(label, (int)x + (int)y * 3);
        if (behave(id, x, y, w, h, hint)) openPicker(c, (int)x, (int)(y + h + 3), onChange);
        g.fill((int)x, (int)y, (int)w, (int)h, fromV3(*c));
        g.bevel((int)x, (int)y, (int)w, (int)h, RGB(210, 205, 196), RGB(18, 17, 16));
        uint32_t tc = luma(*c) > 0.55f ? RGB(20, 20, 20) : RGB(240, 236, 228);
        g.text(x + (w - Gfx::textW(label)) * 0.5f, y + (h - 8) * 0.5f, label, tc);
    }
    bool scrub(const char* label, float x, float y, float w, float* v, float speed, int idx, const char* fmt = "%.2f") {
        uintptr_t id = ID(label, idx);
        bool over = hover(x, y, w, 18);
        if (over) ui.hint = "Drag left/right to change the value (Shift = fine). Mouse wheel also works.";
        if (over && ui.pressed[1]) ui.active = id;
        bool changed = false;
        float k = (SDL_GetModState() & SDL_KMOD_SHIFT) ? 0.1f : 1.f;
        if (ui.active == id && ui.down[1] && ui.mx != ui.pmx) { *v += (ui.mx - ui.pmx) * speed * k; changed = true; }
        if (over && ui.wheel != 0) { *v += ui.wheel * speed * 10.f * k; changed = true; }
        g.inset((int)x, (int)y, (int)w, 18, ui.active == id ? RGB(40, 52, 70) : C::DARK);
        g.text(x + 4, y + 5, label, C::DIM);
        char buf[32];
        std::snprintf(buf, sizeof buf, fmt, *v);
        g.text(x + w - 4 - Gfx::textW(buf), y + 5, buf, C::TEXT);
        return changed;
    }
    void groove(int x, int y, int w) {
        g.fill(x, y, w, 1, RGB(30, 29, 27));
        g.fill(x, y + 1, w, 1, RGB(140, 136, 128));
    }

    // ------------------------------------------------------------ color picker
    void openPicker(V3* target, int x, int y, std::function<void()> onChange) {
        pk = true;
        pkT = target;
        pkChanged = onChange;
        rgb2hsv(*target, pkH, pkS, pkV);
        pkX = std::min(std::max(x, 4), SW - 214);
        pkY = std::min(std::max(y, 4), SH - 204);
    }
    void drawPicker() {
        int x = pkX, y = pkY, w = 210, h = 200;
        g.blend(x + 4, y + 4, w, h, 0xFF000000, 0.5f);
        g.metalPanel(x, y, w, h);
        g.textShadow(x + 8, y + 6, "COLOR", C::HI);
        int sx = x + 10, sy = y + 22, ss = 150;
        for (int j = 0; j < ss; j++)
            for (int i = 0; i < ss; i++)
                g.put(sx + i, sy + j, fromV3(hsv2rgb(pkH, i / (ss - 1.f), 1.f - j / (ss - 1.f))));
        g.bevel(sx - 1, sy - 1, ss + 2, ss + 2, RGB(16, 15, 14), RGB(170, 165, 156));
        int hx = x + 170, hw = 28;
        for (int j = 0; j < ss; j++) g.fill(hx, sy + j, hw, 1, fromV3(hsv2rgb(j / (ss - 1.f), 1, 1)));
        g.bevel(hx - 1, sy - 1, hw + 2, ss + 2, RGB(16, 15, 14), RGB(170, 165, 156));
        uintptr_t idSV = ID("pk_sv"), idH = ID("pk_h");
        if (ui.pressed[1] && ui.in(sx, sy, ss, ss)) ui.active = idSV;
        if (ui.pressed[1] && ui.in(hx, sy, hw, ss)) ui.active = idH;
        bool ch = false;
        if (ui.active == idSV && ui.down[1]) {
            pkS = sat((ui.mx - sx) / (ss - 1.f));
            pkV = sat(1.f - (ui.my - sy) / (ss - 1.f));
            ch = true;
        }
        if (ui.active == idH && ui.down[1]) { pkH = sat((ui.my - sy) / (ss - 1.f)) * 0.9999f; ch = true; }
        if (ch && pkT) {
            *pkT = hsv2rgb(pkH, pkS, pkV);
            if (pkChanged) pkChanged();
        }
        g.ring(sx + pkS * (ss - 1), sy + (1 - pkV) * (ss - 1), 4, 1.5f, pkV > 0.5f ? 0xFF000000 : 0xFFFFFFFF);
        g.fill(hx - 2, sy + (int)(pkH * (ss - 1)) - 1, hw + 4, 3, 0xFFFFFFFF);
        if (pkT) {
            g.fill(x + 10, y + 178, 100, 14, fromV3(*pkT));
            g.bevel(x + 10, y + 178, 100, 14, RGB(16, 15, 14), RGB(170, 165, 156));
        }
        bool ok = pill("OK", x + 140, y + 176, 58, 18);
        if (ok || (ui.pressed[1] && !ui.in(x, y, w, h) && ui.active != idSV && ui.active != idH)) {
            pk = false;
            if (ui.pressed[1]) ui.active = ID("pk_close_swallow");
        }
    }

    // ------------------------------------------------------------ scene operations
    void addObject(int type) {
        pushUndo();
        Object o = makeObject(type, (uint32_t)(SDL_GetTicks() * 2654435761u) ^ (uint32_t)scene.objs.size());
        if (!isInfinitePlane(type)) {
            o.pos.x = scene.cam.target.x;
            o.pos.z = scene.cam.target.z;
            if (type == OT_TERRAIN) o.pos.y = -2;
        }
        int count = 1;
        for (auto& ob : scene.objs) if (ob.type == type) count++;
        if (count > 1) o.name += " " + std::to_string(count);
        o.update();
        scene.objs.push_back(o);
        sel = (int)scene.objs.size() - 1;
        dirty();
        setStatus(std::string("Created ") + o.name);
    }
    void deleteSel() {
        if (!hasSel()) { setStatus("Select an object first"); return; }
        pushUndo();
        std::string n = scene.objs[sel].name;
        scene.objs.erase(scene.objs.begin() + sel);
        sel = -1;
        dirty();
        setStatus("Deleted " + n);
    }
    void duplicateSel() {
        if (!hasSel()) { setStatus("Select an object first"); return; }
        pushUndo();
        Object o = scene.objs[sel];
        if (!isInfinitePlane(o.type)) { o.pos.x += 2.f * std::max(1.f, o.scl.x * 0.6f); o.pos.z += 1.f; }
        o.name += " copy";
        o.update();
        scene.objs.push_back(o);
        sel = (int)scene.objs.size() - 1;
        dirty();
        setStatus("Duplicated");
    }
    void landSel() {
        Object* o = selObj();
        if (!o || isInfinitePlane(o->type)) { setStatus("Select a solid object to land it"); return; }
        pushUndo();
        Scene tmp = scene;
        tmp.objs.erase(tmp.objs.begin() + sel);
        Hit h;
        float y = 0;
        if (intersectScene(tmp, Ray{V3(o->pos.x, 5000, o->pos.z), V3(0, -1, 0)}, 1e-3f, INF, h, true))
            y = 5000 - h.t;
        o->pos.y += y - o->bbLo.y;
        o->update();
        dirty();
        setStatus("Landed " + o->name + " on the surface below");
    }
    void randomizeSel() {
        Object* o = selObj();
        if (!o) { setStatus("Select an object first"); return; }
        pushUndo();
        Rng r(SDL_GetTicks() + 77);
        o->seed = r.nextu();
        if (!isInfinitePlane(o->type) && o->type != OT_LIGHT) o->rot.y = r.range(0, 360);
        if (o->type == OT_STONE) o->rot.x = r.range(-25, 25);
        if (o->type == OT_TERRAIN) {
            auto hm = std::make_shared<Heightmap>(*o->hm);
            int pickGen = r.nextu() % 5;
            if (pickGen == 0) terrain::mountains(*hm, o->seed);
            else if (pickGen == 1) terrain::ridges(*hm, o->seed);
            else if (pickGen == 2) terrain::fractal(*hm, o->seed);
            else if (pickGen == 3) terrain::canyon(*hm, o->seed);
            else terrain::volcano(*hm, o->seed);
            terrain::erode(*hm, o->seed, hm->n * hm->n / 2);
            hm->rebuild();
            o->hm = hm;
        }
        o->update();
        dirty();
        setStatus("Randomized " + o->name);
    }
    void cycleSel(int d) {
        int n = (int)scene.objs.size();
        if (!n) return;
        sel = ((sel < 0 ? (d > 0 ? -1 : 0) : sel) + d + n) % n;
    }
    void newScene() {
        pushUndo();
        scene = emptyScene();
        sel = -1;
        scenePath.clear();
        dirty();
        setStatus("New scene");
    }
    void randomWorld() {
        pushUndo();
        Rng r((uint64_t)SDL_GetTicks() * 31 + 5);
        Scene s;
        int sk = r.nextu() % 8;
        s.sky = skyPresets()[sk];
        if (sk <= 1 || sk >= 5) s.sky.sunAz = r.range(0, 70) * (r.next() < 0.5f ? 1 : -1);
        bool water = r.next() < 0.7f;
        Object gnd = makeObject(OT_GROUND, r.nextu());
        gnd.pos.y = water ? -3 : 0;
        const char* gmats[] = {"Meadow Ground", "Checkerboard", "Red Canyon", "Granite"};
        for (auto& m : materialPresets()) if (m.name == gmats[r.nextu() % 4]) gnd.mat = m;
        gnd.update();
        s.objs.push_back(gnd);
        if (water) { Object w = makeObject(OT_WATER, 2); w.update(); s.objs.push_back(w); }
        int nt = 1 + r.nextu() % 3;
        const char* tmats[] = {"Alpine Terrain", "Red Canyon", "Granite", "Mossy Rock", "Alpine Terrain", "Lava Flow"};
        for (int i = 0; i < nt; i++) {
            Object t = makeObject(OT_TERRAIN, r.nextu());
            auto hm = std::make_shared<Heightmap>();
            hm->resize(256);
            int gsel = r.nextu() % 5;
            if (gsel == 0) terrain::mountains(*hm, t.seed);
            else if (gsel == 1) { terrain::ridges(*hm, t.seed); terrain::edgeFade(*hm); }
            else if (gsel == 2) { terrain::canyon(*hm, t.seed); terrain::edgeFade(*hm); }
            else if (gsel == 3) terrain::volcano(*hm, t.seed);
            else { terrain::fractal(*hm, t.seed); terrain::edgeFade(*hm); }
            terrain::erode(*hm, t.seed, 30000);
            hm->rebuild();
            t.hm = hm;
            const char* mn = tmats[r.nextu() % (sk == 4 ? 6 : 5)];
            for (auto& m : materialPresets()) if (m.name == mn) t.mat = m;
            float sc = r.range(30, 75);
            t.scl = {sc, r.range(12, 36), sc * r.range(0.7f, 1.2f)};
            t.pos = {r.range(-70, 70) * (i ? 1.f : 0.3f), -3.f, r.range(-150, -60)};
            t.rot = {0, r.range(0, 360), 0};
            t.name = "Terrain " + std::to_string(i + 1);
            t.update();
            s.objs.push_back(t);
        }
        int ns = r.nextu() % 5;
        for (int i = 0; i < ns; i++) {
            Object st = makeObject(OT_STONE, r.nextu());
            float sc = r.range(1.f, 3.2f);
            st.scl = {sc, sc * r.range(0.5f, 0.9f), sc * r.range(0.8f, 1.2f)};
            st.pos = {r.range(-20, 20), 0.2f, r.range(-25, -2)};
            st.rot = {0, r.range(0, 360), 0};
            st.update();
            s.objs.push_back(st);
        }
        int prim = r.nextu() % 5;
        int ptypes[] = {OT_SPHERE, OT_SPHERE, OT_TORUS, OT_PYRAMID, OT_CUBE};
        const char* pm[] = {"Chrome", "Glass", "Gold Leaf", "White Marble", "Chrome"};
        Object p = makeObject(ptypes[prim], r.nextu());
        for (auto& m : materialPresets()) if (m.name == pm[r.nextu() % 5]) p.mat = m;
        p.pos = {r.range(-10, 10), r.range(4, 9), r.range(-22, -12)};
        p.scl = V3(r.range(3, 5));
        p.rot = {r.range(0, 40), r.range(0, 360), 0};
        p.update();
        s.objs.push_back(p);
        s.cam = defaultScene().cam;
        scene = s;
        sel = -1;
        dirty();
        setStatus("A new random world. Press Render to see it.");
        startRender();
    }
    void applySky(int i) {
        pushUndo();
        scene.sky = skyPresets()[i];
        dirty();
        setStatus(std::string("Sky: ") + scene.sky.name);
    }
    void startRender() {
        mainR.start(scene, VW, VH, true, 16);
        mainRev = rev;
        mainHas = true;
        mainVer = ~0u;
        setStatus("Rendering...");
    }

    // ------------------------------------------------------------ camera helpers
    Camera cam() {
        Camera c = scene.cam;
        c.update((float)VW / VH);
        return c;
    }
    void orbit(float dx, float dy) {
        Camera& c = scene.cam;
        if (c.view != VIEW_CAMERA) c.view = VIEW_CAMERA;
        c.yaw -= dx * 0.4f;
        c.pitch = clampf(c.pitch + dy * 0.3f, -85.f, 89.f);
        dirty();
    }
    void pan(float dx, float dy) {
        Camera c = cam();
        float s = c.isOrtho() ? 2.f * c.ortho / VH : 2.f * scene.cam.dist * c.tanH / VH;
        scene.cam.target = scene.cam.target - c.right * (dx * s) + c.up * (dy * s);
        dirty();
    }
    void zoom(float w) {
        Camera& c = scene.cam;
        if (c.isOrtho()) c.ortho = clampf(c.ortho * std::pow(0.88f, w), 1.f, 3000.f);
        else c.dist = clampf(c.dist * std::pow(0.88f, w), 1.f, 3000.f);
        dirty();
    }
    void fly(float dx, float dy) {
        Camera c = cam();
        V3 r = c.right; r.y = 0; r = norm(r);
        V3 f = c.fwd + c.up; f.y = 0; f = norm(f);
        float s = (c.isOrtho() ? c.ortho : scene.cam.dist) * 0.006f;
        scene.cam.target += r * (dx * s) + f * (-dy * s);
        dirty();
    }

    int pick(float mx, float my) {
        Camera c = cam();
        int best = -1;
        float bestD = 12;
        for (size_t i = 0; i < scene.objs.size(); i++) {
            const Object& o = scene.objs[i];
            if (o.type != OT_LIGHT) continue;
            V3 cp = c.toCam(o.pos);
            if (!c.isOrtho() && cp.z < 0.1f) continue;
            float sx, sy;
            c.camToScreen(cp, VW, VH, sx, sy);
            float d = std::hypot(sx - mx, sy - my);
            if (d < bestD) { bestD = d; best = (int)i; }
        }
        if (best >= 0) return best;
        Ray r = c.ray(mx + 0.5f, my + 0.5f, VW, VH);
        Hit h;
        if (intersectScene(scene, r, 1e-3f, INF, h, false)) return h.obj;
        return -1;
    }

    static bool canRotate(const Object& o) { return !isInfinitePlane(o.type) && o.type != OT_LIGHT; }
    // turn the selection about a world axis (0 X, 1 Y, 2 Z)
    void rotateSel(int axis, float deg) {
        if (!hasSel() || !canRotate(scene.objs[sel])) { setStatus("Select an object that can rotate first"); return; }
        pushUndo();
        Object& o = scene.objs[sel];
        o.rot = matToEuler(axisRot(axis, deg) * eulerRot(o.rot));
        o.update();
        dirty();
        char buf[64];
        std::snprintf(buf, sizeof buf, "Turned %+.0f deg around %c", deg, "XYZ"[axis]);
        setStatus(buf);
    }
    V3 ringPoint(int axis, const V3& c, float r, float phi) const {
        static const V3 U[3] = {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}}, Vv[3] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
        return c + (U[axis] * std::cos(phi) + Vv[axis] * std::sin(phi)) * r;
    }
    float ringRadius(const Object& o) const { return std::max(0.6f, 0.5f * len(o.bbHi - o.bbLo) * 0.9f); }
    // project a world point to screen pixels; false if behind the camera
    bool toScreen(const Camera& c, const V3& p, float& sx, float& sy, float* depth = nullptr) const {
        V3 cp = c.toCam(p);
        if (!c.isOrtho() && cp.z < 0.2f) return false;
        c.camToScreen(cp, VW, VH, sx, sy);
        sx += VX; sy += VY;
        if (depth) *depth = cp.z;
        return true;
    }
    void drawRotateRings() {
        ringHover = -1;
        if (!hasSel() || editMode != 1 || !canRotate(scene.objs[sel])) { ringActive = -1; return; }
        const Object& o = scene.objs[sel];
        Camera c = cam();
        float r = ringRadius(o), cz = 0, csx, csy;
        if (!toScreen(c, o.pos, csx, csy, &cz)) return;
        static const uint32_t col[3] = {RGB(235, 84, 70), RGB(110, 212, 90), RGB(92, 152, 245)};
        const int N = 72;
        float best = 7.f;  // pick distance in pixels
        int bestAxis = -1;
        float bestPhi = 0;
        for (int a = 0; a < 3; a++) {
            float px = 0, py = 0, pz = 0;
            bool pok = false;
            for (int i = 0; i <= N; i++) {
                float phi = i * 2 * PI / N, x, y, z;
                bool ok = toScreen(c, ringPoint(a, o.pos, r, phi), x, y, &z);
                if (ok && pok) {
                    bool hot = a == ringActive || (ringActive < 0 && a == ringHover);
                    float alpha = (z + pz) * 0.5f > cz ? 0.4f : 0.95f;  // back half fainter
                    // two offset lines give a ~2 px stroke that stands out from the wireframe
                    float sl = std::max(1e-3f, std::hypot(x - px, y - py));
                    float nx = -(y - py) / sl * 0.7f, ny = (x - px) / sl * 0.7f;
                    g.line(px + nx, py + ny, x + nx, y + ny, hot ? C::HI : col[a], alpha);
                    g.line(px - nx, py - ny, x - nx, y - ny, hot ? C::HI : col[a], alpha);
                    // distance from the mouse to this segment
                    float vx = x - px, vy = y - py, wx = ui.mx - px, wy = ui.my - py;
                    float t = clampf((wx * vx + wy * vy) / std::max(1e-4f, vx * vx + vy * vy), 0.f, 1.f);
                    float d = std::hypot(wx - vx * t, wy - vy * t);
                    if (d < best) { best = d; bestAxis = a; bestPhi = (i - 1 + t) * 2 * PI / N; }
                }
                px = x; py = y; pz = z; pok = ok;
            }
        }
        if (ui.enabled && ui.in(VX, VY, VW, VH) && ringActive < 0 && (ui.active == 0 || ui.active == ID("viewport"))) {
            ringHover = bestAxis;
            ringPhi = bestPhi;
        }
        if (ringHover >= 0) {
            static const char* hh[3] = {"Drag the red ring to tilt around the X axis. Hold Ctrl to snap to 15 deg.",
                                        "Drag the green ring to turn around the vertical Y axis. Hold Ctrl to snap to 15 deg.",
                                        "Drag the blue ring to roll around the Z axis. Hold Ctrl to snap to 15 deg."};
            ui.hint = hh[ringHover];
        }
        if (ringActive >= 0) {
            float deg = ringTotal * 57.29578f;
            if (SDL_GetModState() & SDL_KMOD_CTRL) deg = std::round(deg / 15.f) * 15.f;
            char buf[48];
            std::snprintf(buf, sizeof buf, "%c %+.1f deg", "XYZ"[ringActive], deg);
            g.textShadow(ui.mx + 14, ui.my + 10, buf, C::HI);
        }
    }
    void dragRing(float dx, float dy) {
        Object& o = scene.objs[sel];
        Camera c = cam();
        float r = ringRadius(o);
        float phi = ringPhi + ringTotal;
        V3 p = ringPoint(ringActive, o.pos, r, phi), p2 = ringPoint(ringActive, o.pos, r, phi + 0.01f);
        float x0, y0, x1, y1, cx, cy;
        float tx = 0, ty = 0;
        if (toScreen(c, p, x0, y0) && toScreen(c, p2, x1, y1)) { tx = (x1 - x0) / 0.01f; ty = (y1 - y0) / 0.01f; }
        float tl = std::hypot(tx, ty);
        if (tl < 25.f && toScreen(c, o.pos, cx, cy)) {
            // ring seen edge-on at this point: fall back to a direction perpendicular to the centre
            float ex = x0 - cx, ey = y0 - cy, el = std::max(1.f, std::hypot(ex, ey));
            if (tl < 1e-3f) { tx = -ey / el; ty = ex / el; }
            else { tx /= tl; ty /= tl; }
            tx *= 25.f; ty *= 25.f;
            tl = 25.f;
        }
        ringTotal += (dx * tx + dy * ty) / (tl * tl);
        float deg = ringTotal * 57.29578f;
        if (SDL_GetModState() & SDL_KMOD_CTRL) deg = std::round(deg / 15.f) * 15.f;
        o.rot = matToEuler(axisRot(ringActive, deg) * ringR0);
        o.update();
    }

    void applyDrag(float dx, float dy) {
        Object& o = scene.objs[sel];
        Camera c = cam();
        bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        float depth = c.isOrtho() ? c.ortho : std::max(1.f, dot(o.pos - c.pos, c.fwd));
        float s = c.isOrtho() ? (2.f * c.ortho / VH) : (2.f * depth * c.tanH / VH);
        switch (editMode) {
            case 0: {
                bool vertical = shift || isInfinitePlane(o.type);
                if (c.view == VIEW_FRONT || c.view == VIEW_SIDE) {
                    if (!isInfinitePlane(o.type)) o.pos += c.right * (dx * s);
                    o.pos.y -= dy * s;
                } else if (vertical) {
                    o.pos.y -= dy * s;
                } else {
                    V3 r = c.right; r.y = 0; r = norm(r);
                    V3 f = c.fwd + c.up; f.y = 0; f = norm(f);
                    float k = c.isOrtho() ? 1.f : 2.5f;
                    o.pos += r * (dx * s) + f * (-dy * s * k);
                }
                break;
            }
            case 1:
                if (isInfinitePlane(o.type) || o.type == OT_LIGHT) break;
                if (shift) o.rot.z += dx * 0.5f;
                else { o.rot.y += dx * 0.5f; o.rot.x += dy * 0.5f; }
                break;
            case 2: {
                if (isInfinitePlane(o.type)) break;
                float f = std::exp((dx - dy) * 0.006f);
                if (shift) o.scl.y *= f;
                else o.scl = o.scl * f;
                break;
            }
        }
        o.update();
    }

    // ------------------------------------------------------------ wireframe
    void objLines(const Object& o, std::vector<std::vector<V3>>& L) {
        auto circle = [&](int axis, float r, float off, int seg = 36) {
            std::vector<V3> p;
            for (int i = 0; i <= seg; i++) {
                float a = i * 2 * PI / seg, c = std::cos(a) * r, s = std::sin(a) * r;
                if (axis == 1) p.push_back({c, off, s});
                else if (axis == 0) p.push_back({off, c, s});
                else p.push_back({c, s, off});
            }
            L.push_back(p);
        };
        switch (o.type) {
            case OT_SPHERE:
                circle(1, 1, 0); circle(0, 1, 0); circle(2, 1, 0);
                circle(1, 0.866f, 0.5f); circle(1, 0.866f, -0.5f);
                break;
            case OT_STONE: {
                for (int k = 0; k < 6; k++) {
                    std::vector<V3> p;
                    for (int i = 0; i <= 30; i++) {
                        float a = i * 2 * PI / 30;
                        V3 d;
                        if (k < 3) { float ph = k * PI / 3; d = V3(std::cos(a) * std::cos(ph), std::sin(a), std::cos(a) * std::sin(ph)); }
                        else { float yy = (k - 4) * 0.5f, rr = std::sqrt(1 - yy * yy); d = V3(std::cos(a) * rr, yy, std::sin(a) * rr); }
                        d = norm(d);
                        p.push_back(d * stoneRadius(d, o.seed));
                    }
                    L.push_back(p);
                }
                break;
            }
            case OT_CUBE: {
                V3 c[8];
                for (int k = 0; k < 8; k++) c[k] = V3((k & 1) ? 1 : -1, (k & 2) ? 1 : -1, (k & 4) ? 1 : -1);
                int e[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                for (auto& ed : e) L.push_back({c[ed[0]], c[ed[1]]});
                break;
            }
            case OT_CYLINDER:
                circle(1, 1, 1); circle(1, 1, -1);
                for (int i = 0; i < 4; i++) {
                    float a = i * PI / 2;
                    L.push_back({V3(std::cos(a), -1, std::sin(a)), V3(std::cos(a), 1, std::sin(a))});
                }
                break;
            case OT_CONE:
                circle(1, 1, -1); circle(1, 0.5f, 0);
                for (int i = 0; i < 6; i++) {
                    float a = i * PI / 3;
                    L.push_back({V3(std::cos(a), -1, std::sin(a)), V3(0, 1, 0)});
                }
                break;
            case OT_PYRAMID: {
                V3 b[4] = {{-1, -1, -1}, {1, -1, -1}, {1, -1, 1}, {-1, -1, 1}};
                L.push_back({b[0], b[1], b[2], b[3], b[0]});
                for (auto& v : b) L.push_back({v, V3(0, 1, 0)});
                break;
            }
            case OT_TORUS:
                circle(1, 1.35f, 0); circle(1, 0.65f, 0); circle(1, 1, 0.35f); circle(1, 1, -0.35f);
                for (int i = 0; i < 8; i++) {
                    float a = i * PI / 4;
                    std::vector<V3> p;
                    for (int j = 0; j <= 16; j++) {
                        float b = j * 2 * PI / 16;
                        float rr = 1 + 0.35f * std::cos(b);
                        p.push_back({std::cos(a) * rr, 0.35f * std::sin(b), std::sin(a) * rr});
                    }
                    L.push_back(p);
                }
                break;
            case OT_DISC:
                circle(1, 1, 0); circle(1, 0.5f, 0);
                L.push_back({V3(-1, 0, 0), V3(1, 0, 0)});
                L.push_back({V3(0, 0, -1), V3(0, 0, 1)});
                break;
            case OT_TERRAIN: {
                if (!o.hm) break;
                const Heightmap& hm = *o.hm;
                int lines = 28, samples = 48;
                for (int k = 0; k <= lines; k++) {
                    float u = (float)k / lines;
                    std::vector<V3> a, b;
                    for (int s = 0; s <= samples; s++) {
                        float v = (float)s / samples;
                        a.push_back({u * 2 - 1, hm.sample(u, v), v * 2 - 1});
                        b.push_back({v * 2 - 1, hm.sample(v, u), u * 2 - 1});
                    }
                    L.push_back(a);
                    L.push_back(b);
                }
                break;
            }
            case OT_LIGHT: {
                float r = 0.8f;
                L.push_back({V3(-r, 0, 0), V3(r, 0, 0)});
                L.push_back({V3(0, -r, 0), V3(0, r, 0)});
                L.push_back({V3(0, 0, -r), V3(0, 0, r)});
                circle(1, 0.45f, 0, 16); circle(0, 0.45f, 0, 16); circle(2, 0.45f, 0, 16);
                break;
            }
            default: break;
        }
    }

    void drawWireframe() {
        Camera c = cam();
        bool ortho = c.isOrtho();
        auto seg = [&](V3 ca, V3 cb, uint32_t col, float alpha, bool cue) {
            if (!ortho) {
                const float nz = 0.2f;
                if (ca.z < nz && cb.z < nz) return;
                if (ca.z < nz) ca = ca + (cb - ca) * ((nz - ca.z) / (cb.z - ca.z));
                else if (cb.z < nz) cb = cb + (ca - cb) * ((nz - cb.z) / (ca.z - cb.z));
            }
            float x0, y0, x1, y1;
            c.camToScreen(ca, VW, VH, x0, y0);
            c.camToScreen(cb, VW, VH, x1, y1);
            float a = alpha;
            if (cue && !ortho) a *= clampf(1.25f - (ca.z + cb.z) * 0.5f / 380.f, 0.28f, 1.f);
            g.line(VX + x0, VY + y0, VX + x1, VY + y1, col, a);
        };
        float shadowY = -INF;
        for (auto& o : scene.objs)
            if (o.type == OT_GROUND || o.type == OT_WATER) shadowY = std::max(shadowY, o.pos.y);
        if (shadowY == -INF) shadowY = 0;

        // infinite planes
        for (size_t i = 0; i < scene.objs.size(); i++) {
            const Object& o = scene.objs[i];
            if (!isInfinitePlane(o.type)) continue;
            uint32_t col = (int)i == sel ? C::SEL
                           : o.type == OT_WATER ? RGB(90, 165, 215)
                           : o.type == OT_CLOUD ? RGB(220, 220, 236) : RGB(130, 150, 115);
            float sp = o.type == OT_CLOUD ? 50.f : 10.f, ext = o.type == OT_CLOUD ? 1000.f : 320.f;
            V3 ct = scene.cam.target;
            float cx = std::round(ct.x / sp) * sp, cz = std::round(ct.z / sp) * sp;
            int n = (int)(ext / sp);
            for (int k = -n; k <= n; k++) {
                float a = (k == 0) ? 0.6f : 0.32f;
                seg(c.toCam(V3(cx + k * sp, o.pos.y, cz - ext)), c.toCam(V3(cx + k * sp, o.pos.y, cz + ext)), col, a, true);
                seg(c.toCam(V3(cx - ext, o.pos.y, cz + k * sp)), c.toCam(V3(cx + ext, o.pos.y, cz + k * sp)), col, a, true);
            }
        }
        // objects (ground shadows first)
        std::vector<std::vector<V3>> L;
        for (int pass = 0; pass < 2; pass++)
            for (size_t i = 0; i < scene.objs.size(); i++) {
                const Object& o = scene.objs[i];
                if (isInfinitePlane(o.type)) continue;
                if (pass == 0 && (o.bbLo.y < shadowY - 0.5f || o.type == OT_LIGHT || ortho)) continue;
                L.clear();
                objLines(o, L);
                bool isSel = (int)i == sel;
                uint32_t col = isSel ? C::SEL : (o.type == OT_LIGHT ? RGB(255, 220, 120) : RGB(222, 226, 236));
                for (auto& pl : L)
                    for (size_t k = 1; k < pl.size(); k++) {
                        V3 a = o.xf.toWorld(pl[k - 1]), b = o.xf.toWorld(pl[k]);
                        if (pass == 0) {
                            a.y = shadowY; b.y = shadowY;
                            seg(c.toCam(a), c.toCam(b), 0xFF000000, 0.32f, false);
                        } else {
                            seg(c.toCam(a), c.toCam(b), col, isSel ? 1.f : 0.85f, !isSel);
                        }
                    }
            }
        // selection bounding box corners
        if (hasSel() && !isInfinitePlane(scene.objs[sel].type)) {
            const Object& o = scene.objs[sel];
            V3 lo = o.bbLo, hi = o.bbHi;
            for (int k = 0; k < 8; k++) {
                V3 p((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z);
                V3 d = (hi - lo) * 0.2f;
                V3 q[3] = {p + V3((k & 1) ? -d.x : d.x, 0, 0), p + V3(0, (k & 2) ? -d.y : d.y, 0),
                           p + V3(0, 0, (k & 4) ? -d.z : d.z)};
                for (auto& e : q) seg(c.toCam(p), c.toCam(e), C::SEL, 0.9f, false);
            }
        }
    }

    // projected screen rectangle of the selected object
    bool selScreenRect(float& x0, float& y0, float& x1, float& y1) {
        if (!hasSel()) return false;
        const Object& o = scene.objs[sel];
        if (isInfinitePlane(o.type)) return false;
        Camera c = cam();
        x0 = y0 = INF; x1 = y1 = -INF;
        for (int k = 0; k < 8; k++) {
            V3 p((k & 1) ? o.bbHi.x : o.bbLo.x, (k & 2) ? o.bbHi.y : o.bbLo.y, (k & 4) ? o.bbHi.z : o.bbLo.z);
            V3 cp = c.toCam(p);
            if (!c.isOrtho() && cp.z < 0.2f) return false;
            float sx, sy;
            c.camToScreen(cp, VW, VH, sx, sy);
            x0 = std::min(x0, sx); y0 = std::min(y0, sy); x1 = std::max(x1, sx); y1 = std::max(y1, sy);
        }
        return x1 > 0 && y1 > 0 && x0 < VW && y0 < VH;
    }

    bool miniBtn(const char* l, float x, float y, const char* hint) {
        uintptr_t id = ID(l, 4242);
        bool clicked = behave(id, x, y, 16, 16, hint);
        bool over = hover(x, y, 16, 16);
        g.fill((int)x, (int)y, 16, 16, over ? RGB(245, 100, 76) : RGB(186, 52, 40));
        g.bevel((int)x, (int)y, 16, 16, RGB(255, 170, 150), RGB(70, 16, 10));
        g.text(x + 4, y + 4, l, 0xFFFFFFFF);
        return clicked;
    }

    // ------------------------------------------------------------ main screen parts
    void drawTitleBar() {
        g.vgrad(0, 0, SW, 26, RGB(74, 70, 64), RGB(34, 32, 30));
        g.fill(0, 26, SW, 1, RGB(14, 13, 12));
        g.textEmboss(12, 5, "MIRADOR", RGB(236, 206, 140), 2.f);
        g.textEmboss(132, 5, "3D", RGB(130, 176, 230), 2.f);
        const char* names[3] = {"CREATE", "EDIT", "SKY & FOG"};
        const char* hints[3] = {"Create palette: infinite planes, terrains, stones, primitives and lights",
                                "Edit palette: materials, transforms, terrain editing",
                                "Sky & Fog palette: sky presets, sun, haze, fog, clouds"};
        float x = PX + 8;
        for (int i = 0; i < 3; i++) {
            float w = Gfx::textW(names[i]) + 24;
            uintptr_t id = ID("tab", i);
            if (behave(id, x, 3, w, 20, hints[i])) palette = i;
            bool on = palette == i, over = hover(x, 3, w, 20);
            if (on) g.roundRect(x, 4, w, 18, 9, RGB(120, 110, 90), RGB(60, 54, 44));
            else if (over) g.roundRect(x, 4, w, 18, 9, RGB(90, 86, 80), RGB(50, 48, 44));
            g.textShadow(x + 12, 9, names[i], on ? C::HI : (over ? C::TEXT : C::DIM));
            x += w + 6;
        }
        float bx = SW - 6 - 5 * 66;
        if (pill("Keys", bx - 72, 4, 60, 18, keysMenu, "List every keyboard shortcut; click one to run it (K)")) keysMenu = !keysMenu;
        if (pill("New", bx, 4, 60, 18, false, "New scene (Ctrl+N)")) newScene();
        if (pill("Open", bx + 66, 4, 60, 18, false, "Open a .mir scene (Ctrl+O)")) openDialog(1);
        if (pill("Save", bx + 132, 4, 60, 18, false, "Save scene as .mir (Ctrl+S)")) openDialog(2);
        if (pill("Export", bx + 198, 4, 60, 18, false, "Save a PNG at the image size set in Render Options (Ctrl+E)")) openDialog(3);
        if (pill("Help", bx + 264, 4, 60, 18, showHelp, "Show mouse and keyboard controls (F1)")) showHelp = !showHelp;
    }

    void drawCreatePalette() {
        static const int order[] = {OT_WATER, OT_CLOUD, OT_GROUND, -1, OT_TERRAIN, OT_STONE, -1, OT_SPHERE, OT_CUBE,
                                    OT_CYLINDER, OT_CONE, OT_PYRAMID, OT_TORUS, OT_DISC, -1, OT_LIGHT};
        static const char* hints[OT_COUNT] = {
            "Water Plane: an infinite reflective sea",
            "Cloud Plane: an infinite layer of soft clouds",
            "Ground Plane: an infinite ground that meets the horizon",
            "Terrain: a fractal mountain you can sculpt in the Terrain Editor",
            "Stone: a lumpy procedural rock",
            "Sphere", "Cube", "Cylinder", "Cone", "Pyramid", "Torus", "Disc",
            "Radial Light: a glowing point light"};
        float x = PX + 12;
        float groupStart = x;
        const char* groups[] = {"INFINITE PLANES", "TERRAIN", "PRIMITIVES", "LIGHT"};
        int gi = 0;
        for (int t : order) {
            if (t < 0) {
                g.textShadow(groupStart + (x - groupStart - 4 - Gfx::textW(groups[gi])) * 0.5f, PY + 67, groups[gi], C::DIM);
                gi++;
                g.fill((int)x + 5, PY + 8, 1, 58, RGB(30, 29, 27));
                g.fill((int)x + 6, PY + 8, 1, 58, RGB(140, 136, 128));
                x += 16;
                groupStart = x;
                continue;
            }
            if (tile(ID("create", t), icons[t], x, PY + 3, hints[t])) addObject(t);
            x += 68;
        }
        g.textShadow(groupStart + (x - groupStart - 4 - Gfx::textW(groups[gi])) * 0.5f, PY + 67, groups[gi], C::DIM);
        x += 14;
        g.fill((int)x - 6, PY + 8, 1, 58, RGB(30, 29, 27));
        g.fill((int)x - 5, PY + 8, 1, 58, RGB(140, 136, 128));
        float w = PX + PW - 10 - x;
        if (pill("Random World", x, PY + 10, w, 22, false, "Generate a surprising new landscape and render it"))
            randomWorld();
        if (pill("Demo Scene", x, PY + 38, w, 22, false, "Load the demo landscape")) {
            pushUndo();
            scene = defaultScene();
            sel = -1;
            dirty();
        }
    }

    void drawEditPalette() {
        Object* o = selObj();
        float x = PX + 10;
        if (o && palette == 1 && (sel != selThumbObj || (rev != selThumbRev && ui.active == 0))) {
            selThumb = toImg(renderNow(materialScene(o->mat), 60, 60, false), 60, 60);
            selThumbObj = sel;
            selThumbRev = rev;
        }
        if (!o) { selThumb = Img(60, 60, RGB(30, 30, 32)); selThumbObj = -2; }
        if (tile(ID("mattile"), selThumb, x, PY + 3, "Materials Lab: edit the surface of the selected object (M)"))
            openMaterialLab();
        g.textShadow(x + 2, PY + 67, "MATERIAL", C::DIM);
        x += 76;
        const char* modes[3] = {"Move", "Rotate", "Resize"};
        const char* mh[3] = {"Move mode: drag objects across the ground. Shift+drag moves up/down (Q)",
                             "Rotate mode: drag the colored rings to turn around one axis, or drag the object to spin freely (W)",
                             "Resize mode: drag to scale objects. Shift+drag scales height only (E)"};
        for (int i = 0; i < 3; i++)
            if (pill(modes[i], x, PY + 5 + i * 23, 84, 20, editMode == i, mh[i])) editMode = i;
        x += 96;
        bool has = o != nullptr;
        if (pill("Attributes", x, PY + 5, 100, 20, false, "Exact position, rotation, size and name (A)", has)) openAttributes();
        if (pill("Terrain Ed.", x, PY + 28, 100, 20, false, "Open the Terrain Editor for the selected terrain (T)",
                 has && o->type == OT_TERRAIN))
            openTerrainEditor();
        if (pill("Land", x, PY + 51, 100, 20, false, "Drop the object onto the surface below it (L)", has)) landSel();
        x += 108;
        if (pill("Duplicate", x, PY + 5, 100, 20, false, "Duplicate the selection (Ctrl+D)", has)) duplicateSel();
        if (pill("Delete", x, PY + 28, 100, 20, false, "Delete the selection (Del)", has)) deleteSel();
        if (pill("Randomize", x, PY + 51, 100, 20, false, "New random shape / rotation for the selection", has)) randomizeSel();
        x += 108;
        if (pill("Undo", x, PY + 5, 80, 20, false, "Undo (Ctrl+Z)", !undoS.empty())) undo();
        if (pill("Redo", x, PY + 28, 80, 20, false, "Redo (Ctrl+Y)", !redoS.empty())) redo();
        if (pill("Deselect", x, PY + 51, 80, 20, false, "Clear the selection", has)) sel = -1;
        x += 92;
        {
            bool rot = has && canRotate(*o);
            static const char* ax[3] = {"X", "Y", "Z"};
            static const char* hm[3] = {"Tilt back 15 deg around the X axis", "Turn left 15 deg around the vertical Y axis",
                                        "Roll left 15 deg around the Z axis"};
            static const char* hp[3] = {"Tilt forward 15 deg around the X axis", "Turn right 15 deg around the vertical Y axis",
                                        "Roll right 15 deg around the Z axis"};
            for (int a = 0; a < 3; a++) {
                float yy = PY + 5 + a * 23;
                char lm[8], lp[8];
                std::snprintf(lm, sizeof lm, "%s-", ax[a]);
                std::snprintf(lp, sizeof lp, "%s+", ax[a]);
                if (pill(lm, x, yy, 40, 20, false, hm[a], rot)) rotateSel(a, -15);
                if (pill(lp, x + 44, yy, 40, 20, false, hp[a], rot)) rotateSel(a, 15);
            }
            x += 96;
        }
        float w = PX + PW - 10 - x;
        g.inset((int)x, PY + 6, (int)w, 62, RGB(26, 25, 24));
        if (pill("<", x + 4, PY + 10, 22, 18, false, "Select previous object (Shift+Tab)")) cycleSel(-1);
        if (pill(">", x + w - 26, PY + 10, 22, 18, false, "Select next object (Tab)")) cycleSel(1);
        if (o) {
            g.textShadow(x + 34, PY + 14, o->name.substr(0, 28), C::HI);
            g.textShadow(x + w - 34 - Gfx::textW(objTypeName(o->type)), PY + 14, objTypeName(o->type), C::DIM);
            char buf[160];
            std::snprintf(buf, sizeof buf, "Pos  %7.2f %7.2f %7.2f", o->pos.x, o->pos.y, o->pos.z);
            g.text(x + 10, PY + 34, buf, C::TEXT);
            std::snprintf(buf, sizeof buf, "Rot  %6.1f %6.1f %6.1f  Size %5.2f %5.2f %5.2f", o->rot.x, o->rot.y,
                          o->rot.z, o->scl.x, o->scl.y, o->scl.z);
            g.text(x + 10, PY + 48, buf, C::TEXT);
        } else {
            g.textShadow(x + 34, PY + 14, "Nothing selected", C::DIM);
            g.text(x + 10, PY + 38, "Click an object in the view, or use < > to pick one.", C::DIM);
        }
    }

    void sunBall(float cx, float cy, float r) {
        uintptr_t id = ID("sunball");
        bool over = hover(cx - r, cy - r, 2 * r, 2 * r);
        if (over) ui.hint = "Sun control: drag to move the sun. A sun on the front of the ball lights the scene from behind you.";
        if (over && ui.pressed[1]) ui.active = id;
        Sky& k = scene.sky;
        if (ui.active == id && ui.down[1] && (ui.mx != ui.pmx || ui.my != ui.pmy)) {
            k.sunAz -= (ui.mx - ui.pmx) * 1.2f;
            k.sunEl = clampf(k.sunEl - (ui.my - ui.pmy) * 0.8f, -89.f, 89.f);
            k.sunAz = std::fmod(k.sunAz + 720.f, 360.f);
            dirty();
        }
        g.sphere(cx, cy, r, V3(0.28f, 0.4f, 0.62f), 0);
        g.ring(cx, cy, r, 1.2f, RGB(16, 16, 20), 0.8f);
        // horizon ellipse
        Camera c = cam();
        V3 sd = k.sunDir();
        V3 v(dot(sd, c.right), dot(sd, c.up), -dot(sd, c.fwd));
        for (int i = 0; i < 48; i++) {
            float a0 = i * 2 * PI / 48, a1 = (i + 1) * 2 * PI / 48;
            V3 p0(std::cos(a0), 0, std::sin(a0)), p1(std::cos(a1), 0, std::sin(a1));
            V3 q0(dot(p0, c.right), dot(p0, c.up), -dot(p0, c.fwd)), q1(dot(p1, c.right), dot(p1, c.up), -dot(p1, c.fwd));
            if (q0.z > 0 && q1.z > 0) g.line(cx + q0.x * r, cy - q0.y * r, cx + q1.x * r, cy - q1.y * r, 0xFFFFFFFF, 0.35f);
        }
        float sx = cx + v.x * r * 0.92f, sy = cy - v.y * r * 0.92f;
        if (v.z > 0) {
            g.disk(sx, sy, 6, fromV3(k.sunColor));
            g.ring(sx, sy, 7, 1.5f, RGB(255, 250, 220));
        } else {
            g.disk(sx, sy, 4, fromV3(k.sunColor), 0.45f);
            g.ring(sx, sy, 5, 1.f, RGB(255, 250, 220), 0.4f);
        }
    }

    void drawSkyPalette() {
        float x = PX + 10;
        const auto& sp = skyPresets();
        for (int i = 0; i < (int)sp.size(); i++) {
            static std::string hints[8];
            hints[i] = "Sky preset: " + sp[i].name;
            if (tile(ID("sky", i), skyThumbs[i], x + i * 70, PY + 3, hints[i].c_str(), scene.sky.name == sp[i].name))
                applySky(i);
        }
        Sky& k = scene.sky;
        auto ch = [this] { dirty(); scene.sky.name = "Custom"; };
        const char* sn[6] = {"Sky", "Horizon", "Sun", "Haze", "Fog", "Clouds"};
        V3* sc[6] = {&k.zenith, &k.horizon, &k.sunColor, &k.hazeColor, &k.fogColor, &k.cloudColor};
        const char* sh[6] = {"Sky color overhead", "Sky color at the horizon", "Sun light color", "Haze color",
                             "Fog color", "Cloud color"};
        for (int i = 0; i < 6; i++) swatch(sn[i], x + i * 93, PY + 54, 88, 16, sc[i], ch, sh[i]);
        x += 566;
        sunBall(x + 32, PY + 30, 26);
        if (pill("Shadows", x, PY + 58, 64, 14, k.shadows, "Toggle cast shadows")) { k.shadows = !k.shadows; dirty(); }
        x += 76;
        struct W { const char* l; float* v; float lo, hi; const char* h; const char* f; };
        W ws[8] = {{"Haze", &k.haze, 0, 1, "Haze: distance blur toward the haze color", "%.2f"},
                   {"Fog", &k.fog, 0, 1, "Fog density: ground-hugging fog", "%.2f"},
                   {"Fog Ht", &k.fogHeight, 0.5f, 60, "Fog height in world units", "%.1f"},
                   {"Ambient", &k.ambient, 0, 1.5f, "Ambient sky light", "%.2f"},
                   {"Clouds", &k.cloudCover, 0, 1, "Cloud cover", "%.2f"},
                   {"Cloud Ht", &k.cloudHeight, 60, 1500, "Cloud layer altitude", "%.0f"},
                   {"Sun Pwr", &k.sunPower, 0, 3, "Sun brightness", "%.2f"},
                   {"Stars", &k.stars, 0, 1, "Star brightness (visible at night)", "%.2f"}};
        for (int i = 0; i < 8; i++) {
            float wx = x + (i % 4) * 113, wy = PY + 6 + (i / 4) * 34;
            if (wheel(ws[i].l, wx, wy, 104, ws[i].v, ws[i].lo, ws[i].hi, ws[i].h, ws[i].f)) ch();
        }
    }

    void drawTrackball(float cx, float cy, float r) {
        uintptr_t id = ID("trackball");
        bool over = hover(cx - r, cy - r, 2 * r, 2 * r);
        if (over) ui.hint = "Camera trackball: drag to orbit the camera around its target";
        if (over && ui.pressed[1]) ui.active = id;
        if (ui.active == id && ui.down[1] && (ui.mx != ui.pmx || ui.my != ui.pmy)) orbit(ui.mx - ui.pmx, ui.my - ui.pmy);
        g.sphere(cx, cy, r, V3(1.f), 1);
        Camera c = cam();
        auto P = [&](const V3& p, float& sx, float& sy) {
            V3 q(dot(p, c.right), dot(p, c.up), -dot(p, c.fwd));
            sx = cx + q.x * r;
            sy = cy - q.y * r;
            return q.z;
        };
        for (int k = 0; k < 6; k++) {
            float a = k * PI / 6;
            for (int i = 0; i < 32; i++) {
                float b0 = i * 2 * PI / 32, b1 = (i + 1) * 2 * PI / 32;
                V3 p0(std::cos(a) * std::cos(b0), std::sin(b0), std::sin(a) * std::cos(b0));
                V3 p1(std::cos(a) * std::cos(b1), std::sin(b1), std::sin(a) * std::cos(b1));
                float x0, y0, x1, y1;
                if (P(p0, x0, y0) > 0 && P(p1, x1, y1) > 0) g.line(x0, y0, x1, y1, RGB(20, 40, 80), 0.5f);
            }
        }
        for (int la = -2; la <= 2; la++) {
            float y = la * 0.38f, rr = std::sqrt(1 - y * y);
            for (int i = 0; i < 32; i++) {
                float b0 = i * 2 * PI / 32, b1 = (i + 1) * 2 * PI / 32;
                float x0, y0, x1, y1;
                if (P(V3(std::cos(b0) * rr, y, std::sin(b0) * rr), x0, y0) > 0 &&
                    P(V3(std::cos(b1) * rr, y, std::sin(b1) * rr), x1, y1) > 0)
                    g.line(x0, y0, x1, y1, la == 0 ? RGB(150, 40, 30) : RGB(20, 40, 80), la == 0 ? 0.8f : 0.5f);
            }
        }
    }

    void pad(const char* name, float x, float y, float w, float h, int kind, const char* hint) {
        uintptr_t id = ID(name);
        bool over = hover(x, y, w, h);
        if (over) ui.hint = hint;
        if (over && ui.pressed[1]) ui.active = id;
        bool act = ui.active == id && ui.down[1];
        if (act && (ui.mx != ui.pmx || ui.my != ui.pmy)) {
            float dx = ui.mx - ui.pmx, dy = ui.my - ui.pmy;
            Camera& c = scene.cam;
            if (kind == 0) fly(dx, dy);
            else if (kind == 1) { c.target.y -= dy * (c.isOrtho() ? c.ortho : c.dist) * 0.004f; dirty(); }
            else zoom(-dy * 0.08f);
        }
        g.inset((int)x, (int)y, (int)w, (int)h, act ? RGB(40, 50, 66) : RGB(30, 29, 28));
        float cx = x + w / 2, cy = y + h / 2;
        uint32_t col = over ? C::HI : RGB(190, 186, 176);
        auto arrow = [&](float ax, float ay, float dx, float dy) {
            g.line(cx, cy, ax, ay, col, 0.9f);
            g.line(ax, ay, ax - dx * 4 + dy * 3, ay - dy * 4 - dx * 3, col);
            g.line(ax, ay, ax - dx * 4 - dy * 3, ay - dy * 4 + dx * 3, col);
        };
        if (kind == 0) { arrow(cx + 14, cy, 1, 0); arrow(cx - 14, cy, -1, 0); arrow(cx, cy - 12, 0, -1); arrow(cx, cy + 12, 0, 1); }
        else if (kind == 1) { arrow(cx, cy - 12, 0, -1); arrow(cx, cy + 12, 0, 1); }
        else {
            g.ring(cx, cy, 10, 1.5f, col);
            g.line(cx - 5, cy, cx + 5, cy, col);
            g.line(cx, cy - 5, cx, cy + 5, col);
        }
        g.textCenter(x + w / 2, y + h + 3, name, C::DIM);
    }

    void drawLeftPanel() {
        g.metalPanel(4, 28, 154, 740);
        g.inset(9, 33, NW, NH, RGB(0, 0, 0));
        g.blit(nanoImg, 9, 33);
        if (ui.in(9, 33, NW, NH)) ui.hint = "Nano preview: a quick live render of the camera view";
        g.textCenter(81, 125, "CAMERA", C::DIM);
        drawTrackball(81, 171, 33);
        pad("PAN", 9, 212, 44, 38, 0, "Drag to slide the camera across the landscape");
        pad("LIFT", 59, 212, 44, 38, 1, "Drag up/down to raise or lower the camera");
        pad("ZOOM", 109, 212, 44, 38, 2, "Drag up/down to move the camera closer or farther");
        const char* vn[4] = {"Cam", "Top", "Frnt", "Side"};
        const char* vh[4] = {"Camera view (1)", "Top view (2)", "Front view (3)", "Side view (4)"};
        for (int i = 0; i < 4; i++)
            if (pill(vn[i], 9 + i * 36.5f, 266, 34, 16, scene.cam.view == i, vh[i])) { scene.cam.view = i; dirty(); }
        if (wheel("Field of View", 9, 288, 144, &scene.cam.fov, 15, 110, "Camera lens angle in degrees", "%.0f")) dirty();
        if (pill("Reset Camera", 9, 316, 144, 16, false, "Return the camera to a standard view (Home)")) {
            scene.cam.view = VIEW_CAMERA; scene.cam.yaw = 6; scene.cam.pitch = 6; scene.cam.dist = 55;
            scene.cam.target = {0, 7, -30}; scene.cam.fov = 58;
            dirty();
        }
        groove(9, 340, 144);
        // render sphere
        {
            float cx = 81, cy = 378, r = 27;
            uintptr_t id = ID("render");
            bool clicked = behave(id, cx - r, cy - r, 2 * r, 2 * r, "Render the scene (R). Press again or Esc to stop.");
            bool over = hover(cx - r, cy - r, 2 * r, 2 * r);
            bool down = ui.active == id && ui.down[1];
            bool busy = mainR.running();
            V3 base = busy ? V3(0.95f, 0.55f, 0.2f) : V3(0.25f, 0.5f, 0.95f);
            if (over) base = base * 1.15f;
            if (down) base = base * 0.7f;
            g.disk(cx + 2, cy + 3, r, 0xFF000000, 0.4f);
            g.sphere(cx, cy, r, base, 0);
            g.textCenter(cx, 411, busy ? "RENDERING" : "RENDER", busy ? C::HI : C::TEXT);
            if (clicked) {
                if (busy) { mainR.cancel(); setStatus("Render stopped"); }
                else startRender();
            }
        }
        {
            int& a = scene.render.aa;
            if (pill("AA", 9, 428, 46, 16, a > 0, "Anti-aliasing on/off (pick the level in Render Options)")) {
                if (a > 0) { lastAA = a; a = 0; }
                else a = lastAA > 0 ? lastAA : 1;
            }
        }
        if (pill("Wire", 58, 428, 46, 16, wireOver, "Always show the wireframe over the render (Space)")) wireOver = !wireOver;
        if (pill("Ghost", 107, 428, 46, 16, ghost, "Keep the old render, dimmed, behind the wireframe after you change the scene (G)")) ghost = !ghost;
        bool anyBusy = mainR.running() || fileActive;
        if (pill("Stop", 9, 448, 70, 16, false, "Stop rendering (Esc)", anyBusy)) stopRenders();
        if (pill("Save PNG", 83, 448, 70, 16, false, "Save a PNG at the image size set in Render Options (Ctrl+E)", !fileActive)) openDialog(3);
        g.inset(9, 472, 144, 8, C::DARK);
        float prog = fileActive ? fileR.progress() : (mainHas ? mainR.progress() : 0.f);
        if (fileActive) g.vgrad(9, 472, (int)(144 * prog), 8, RGB(250, 200, 120), RGB(150, 90, 30));
        else g.vgrad(9, 472, (int)(144 * prog), 8, RGB(130, 180, 240), RGB(40, 80, 150));
        char buf[64];
        if (fileActive) std::snprintf(buf, sizeof buf, "File %3.0f%% %6.1fs", prog * 100.f, fileR.elapsed());
        else if (!mainHas) std::snprintf(buf, sizeof buf, "Ready");
        else if (mainR.running()) std::snprintf(buf, sizeof buf, "Pass %d/%d %5.1fs", mainR.passIndex() + 1, mainR.passCount(), mainR.elapsed());
        else if (mainR.finished()) std::snprintf(buf, sizeof buf, "Done in %.1fs", mainR.elapsed());
        else std::snprintf(buf, sizeof buf, "Stopped");
        g.textCenter(81, 486, buf, fileActive ? C::HI : C::TEXT);
        if (pill("Render Options...", 9, 498, 144, 16, dlg == DLG_RENDER,
                 "Image size, anti-aliasing, reflections, exposure - and Render to File (O)"))
            openRenderOptions();
        groove(9, 520, 144);
        g.textCenter(81, 526, "OBJECTS", C::DIM);
        // object list
        int lx = 9, ly = 538, lw = 144, lh = 226, rows = lh / 12;
        g.inset(lx, ly, lw, lh, RGB(24, 23, 22));
        int n = (int)scene.objs.size();
        bool overList = hover(lx, ly, lw, lh);
        if (overList) {
            ui.hint = "Object list: click to select. Mouse wheel scrolls.";
            if (ui.wheel != 0) listScroll -= (int)ui.wheel;
        }
        listScroll = std::max(0, std::min(listScroll, std::max(0, n - rows)));
        for (int r = 0; r < rows && r + listScroll < n; r++) {
            int i = r + listScroll;
            const Object& o = scene.objs[i];
            float y = ly + r * 12 + 1;
            if (i == sel) g.fill(lx, (int)y, lw, 12, RGB(110, 40, 32));
            else if (overList && ui.in(lx, y, lw, 12)) g.fill(lx, (int)y, lw, 12, RGB(50, 50, 56));
            static const uint32_t tc[OT_COUNT] = {0xFF5AA5D7, 0xFFDDDDEE, 0xFF829673, 0xFFB49664, 0xFF9A928A,
                                                  0xFFC8C8D2, 0xFFC8C8D2, 0xFFC8C8D2, 0xFFC8C8D2, 0xFFC8C8D2,
                                                  0xFFC8C8D2, 0xFFC8C8D2, 0xFFFFDC78};
            g.disk(lx + 6, y + 6, 3, tc[o.type]);
            g.text(lx + 13, y + 2, o.name.substr(0, 16), i == sel ? 0xFFFFFFFF : C::TEXT);
            if (overList && ui.pressed[1] && ui.in(lx, y, lw, 12)) { sel = i; ui.active = ID("list"); }
        }
    }

    void drawViewport() {
        bool stale = rev != mainRev;
        bool rendering = mainR.running();
        g.clip(VX, VY, VW, VH);
        // "ghost": keep showing the out-of-date render, dimmed, under the wireframe
        bool showImg = mainHas && (!stale || ghost || rendering);
        if (showImg) g.blit(mainImg, VX, VY, stale ? 0.5f : 1.f);
        else {
            g.vgrad(VX, VY, VW, VH / 2, RGB(58, 62, 72), RGB(34, 36, 41));
            g.vgrad(VX, VY + VH / 2, VW, VH - VH / 2, RGB(30, 30, 32), RGB(18, 18, 19));
        }
        bool showWire = !mainHas || stale || wireOver;
        if (rendering && !stale && !wireOver) showWire = false;
        if (showWire) drawWireframe();
        drawOutputFrame();
        if (showWire) drawRotateRings();
        else { ringHover = -1; ringActive = -1; }
        g.noclip();
        g.bevel(VX - 2, VY - 2, VW + 4, VH + 4, RGB(16, 15, 14), RGB(150, 146, 138), 2);
        const char* vn[4] = {"CAMERA VIEW", "TOP VIEW", "FRONT VIEW", "SIDE VIEW"};
        g.textShadow(VX + 8, VY + 6, vn[scene.cam.view], RGB(200, 196, 186));
        if (stale && mainHas) g.textShadow(VX + VW - 8 - Gfx::textW("Scene changed - press Render"), VY + 6,
                                          "Scene changed - press Render", C::HI);

        // floating object buttons (A M E L)
        float x0, y0, x1, y1;
        if (showWire && selScreenRect(x0, y0, x1, y1)) {
            float bx = std::min(VX + x1 + 6, (float)VX + VW - 20), by = std::max(VY + y0, (float)VY + 22);
            by = std::min(by, (float)VY + VH - 80);
            if (miniBtn("A", bx, by, "Attributes: exact position, rotation, size")) openAttributes();
            if (miniBtn("M", bx, by + 19, "Materials Lab")) openMaterialLab();
            float yy = by + 38;
            if (scene.objs[sel].type == OT_TERRAIN) {
                if (miniBtn("E", bx, yy, "Terrain Editor")) openTerrainEditor();
                yy += 19;
            }
            if (miniBtn("L", bx, yy, "Land: drop onto the surface below")) landSel();
        }

        if (showHelp) drawHelp();

        // viewport mouse interaction
        bool overV = ui.enabled && ui.in(VX, VY, VW, VH);
        uintptr_t vid = ID("viewport");
        if (overV && ui.active == 0 && (ui.pressed[1] || ui.pressed[2] || ui.pressed[3])) {
            ui.active = vid;
            vpButton = ui.pressed[1] ? 1 : (ui.pressed[3] ? 3 : 2);
            if (vpButton == 1 && ringHover >= 0 && hasSel()) {
                ringActive = ringHover;
                ringTotal = 0;
                ringR0 = eulerRot(scene.objs[sel].rot);
                pushUndo();
                vpDrag = false;
            } else if (vpButton == 1) {
                int p = pick(ui.mx - VX, ui.my - VY);
                sel = p;
                dragUndo = false;
                vpDrag = p >= 0;
                if (ui.dbl && p >= 0) openMaterialLab();
            }
        }
        if (ui.active == vid) {
            float dx = ui.mx - ui.pmx, dy = ui.my - ui.pmy;
            if (dx != 0 || dy != 0) {
                if (vpButton == 1 && ringActive >= 0 && hasSel()) {
                    dragRing(dx, dy);
                    dirty();
                } else if (vpButton == 1 && vpDrag && hasSel()) {
                    if (!dragUndo) { pushUndo(); dragUndo = true; }
                    applyDrag(dx, dy);
                    dirty();
                } else if (vpButton == 3) orbit(dx, dy);
                else if (vpButton == 2) pan(dx, dy);
            }
        }
        if (ringActive >= 0 && !ui.down[1]) {
            char buf[64];
            const V3& r = scene.objs[sel].rot;
            std::snprintf(buf, sizeof buf, "Rotation %.1f %.1f %.1f", r.x, r.y, r.z);
            setStatus(buf);
            ringActive = -1;
        }
        if (overV) {
            if (ui.wheel != 0) zoom(ui.wheel);
            if (ui.hint.empty())
                ui.hint = "Click to select - drag to move/rotate/resize - right drag orbits - middle drag pans - wheel zooms";
        }
    }

    // ------------------------------------------------------------ keyboard shortcut drop-down
    struct KeyItem {
        const char* label;  // nullptr = column break
        const char* keys;   // nullptr = section header
        SDL_Keycode key;    // SDLK_UNKNOWN = information only
        SDL_Keymod mod;
        int state;          // 1 wire, 2 ghost, 3..5 edit mode
    };
    int kmX = 0, kmY = 0, kmW = 0, kmH = 0;
    static const std::vector<KeyItem>& keyItems() {
        static const SDL_Keymod N = SDL_KMOD_NONE, C = SDL_KMOD_LCTRL, S = SDL_KMOD_LSHIFT;
        static const std::vector<KeyItem> items = {
            {"FILE", nullptr, 0, N, 0},
            {"New scene", "Ctrl+N", SDLK_N, C, 0},
            {"Open scene...", "Ctrl+O", SDLK_O, C, 0},
            {"Save scene...", "Ctrl+S", SDLK_S, C, 0},
            {"Save PNG...", "Ctrl+E", SDLK_E, C, 0},
            {"EDIT", nullptr, 0, N, 0},
            {"Undo", "Ctrl+Z", SDLK_Z, C, 0},
            {"Redo", "Ctrl+Y", SDLK_Y, C, 0},
            {"Duplicate", "Ctrl+D", SDLK_D, C, 0},
            {"Delete", "Del", SDLK_DELETE, N, 0},
            {"Next object", "Tab", SDLK_TAB, N, 0},
            {"Previous object", "Shift+Tab", SDLK_TAB, S, 0},
            {"Deselect / stop render", "Esc", SDLK_ESCAPE, N, 0},
            {"TOOLS", nullptr, 0, N, 0},
            {"Move mode", "Q", SDLK_Q, N, 3},
            {"Rotate mode", "W", SDLK_W, N, 4},
            {"Resize mode", "E", SDLK_E, N, 5},
            {"Materials Lab", "M", SDLK_M, N, 0},
            {"Terrain Editor", "T", SDLK_T, N, 0},
            {"Attributes", "A", SDLK_A, N, 0},
            {"Land on surface", "L", SDLK_L, N, 0},
            {"Turn left / right 15 deg", "[  ]", SDLK_UNKNOWN, N, 0},
            {nullptr, nullptr, 0, N, 0},
            {"RENDER", nullptr, 0, N, 0},
            {"Render / stop", "R  F5", SDLK_R, N, 0},
            {"Wireframe over render", "Space", SDLK_SPACE, N, 1},
            {"Ghost old render", "G", SDLK_G, N, 2},
            {"Render options...", "O", SDLK_O, N, 0},
            {"Render to file...", "Ctrl+R", SDLK_R, C, 0},
            {"CAMERA", nullptr, 0, N, 0},
            {"Camera view", "1", SDLK_1, N, 0},
            {"Top view", "2", SDLK_2, N, 0},
            {"Front view", "3", SDLK_3, N, 0},
            {"Side view", "4", SDLK_4, N, 0},
            {"Reset camera", "Home", SDLK_HOME, N, 0},
            {"Orbit camera", "Arrows", SDLK_UNKNOWN, N, 0},
            {"MOUSE", nullptr, 0, N, 0},
            {"Select, then drag", "Left drag", SDLK_UNKNOWN, N, 0},
            {"Vertical / roll", "Shift+drag", SDLK_UNKNOWN, N, 0},
            {"Orbit camera", "Right drag", SDLK_UNKNOWN, N, 0},
            {"Pan camera", "Middle drag", SDLK_UNKNOWN, N, 0},
            {"Zoom camera", "Wheel", SDLK_UNKNOWN, N, 0},
            {"HELP", nullptr, 0, N, 0},
            {"Controls overlay", "F1", SDLK_F1, N, 0},
            {"This menu", "K", SDLK_K, N, 0},
        };
        return items;
    }
    // screen centre of a menu row (used by the self-test); valid after the menu has been drawn once
    bool keyItemPos(const char* label, float& cx, float& cy) {
        int col = 0, row = 0;
        for (auto& it : keyItems()) {
            if (!it.label) { col++; row = 0; continue; }
            if (it.keys && std::strcmp(it.label, label) == 0) {
                cx = kmX + 8 + col * (262 + 8) + 131;
                cy = kmY + 8 + row * 15 + 7;
                return true;
            }
            row++;
        }
        return false;
    }
    void drawKeysMenu(bool clickedNow) {
        const int colW = 262, rowH = 15, pad = 8;
        const auto& items = keyItems();
        int rows = 0, maxRows = 0;
        for (auto& it : items) {
            if (!it.label) { maxRows = std::max(maxRows, rows); rows = 0; continue; }
            rows++;
        }
        maxRows = std::max(maxRows, rows);
        kmW = colW * 2 + pad * 3;
        kmH = maxRows * rowH + pad * 2;
        kmX = SW - 6 - 5 * 66 - 72 + 60 - kmW;
        kmY = 25;
        g.blend(kmX + 4, kmY + 5, kmW, kmH, 0xFF000000, 0.45f);
        g.fill(kmX, kmY, kmW, kmH, RGB(36, 35, 33));
        g.bevel(kmX, kmY, kmW, kmH, RGB(150, 146, 138), RGB(14, 13, 12), 1);
        int col = 0, row = 0;
        bool hit = false;
        for (auto& it : items) {
            if (!it.label) { col++; row = 0; continue; }
            int x = kmX + pad + col * (colW + pad), y = kmY + pad + row * rowH;
            row++;
            if (!it.keys) {
                g.textShadow(x + 2, y + 4, it.label, C::HI);
                g.fill(x + Gfx::textW(it.label) + 8, y + 7, colW - Gfx::textW(it.label) - 10, 1, RGB(90, 86, 80));
                continue;
            }
            bool action = it.key != SDLK_UNKNOWN;
            bool over = action && ui.in(x, y, colW, rowH);
            if (over) {
                g.fill(x, y, colW, rowH, RGB(126, 104, 62));
                ui.hint = "Click to run this command";
            }
            bool on = (it.state == 1 && wireOver) || (it.state == 2 && ghost) ||
                      (it.state >= 3 && editMode == it.state - 3);
            if (on) g.disk(x + 6, y + 7, 3, C::HI);
            g.text(x + 14, y + 4, it.label, action ? (over ? 0xFFFFFFFF : C::TEXT) : C::DIM);
            g.text(x + colW - 4 - Gfx::textW(it.keys), y + 4, it.keys, over ? C::HI : RGB(170, 196, 232));
            if (over && clickedNow) {
                hit = true;
                keysMenu = false;
                SDL_KeyboardEvent ev{};
                ev.key = it.key;
                ev.mod = it.mod;
                handleKey(ev);
            }
        }
        // a click anywhere outside the menu closes it; it is swallowed so nothing underneath reacts
        if (clickedNow && !hit && !ui.in(kmX, kmY, kmW, kmH)) keysMenu = false;
        if (clickedNow) ui.active = ID("keysMenu");
    }

    void drawHelp() {
        int x = VX + VW / 2 - 300, y = VY + 50, w = 600, h = 440;
        g.blend(x, y, w, h, RGB(10, 12, 16), 0.82f);
        g.rect(x, y, w, h, RGB(120, 116, 108));
        g.textShadow(x + 20, y + 16, "MIRADOR 3D CONTROLS", C::HI, 2);
        std::string ver = std::string("v") + MIRADOR_VERSION + "  GPL-3.0+";
        g.text(x + w - 16 - Gfx::textW(ver), y + 20, ver, C::DIM);
        const char* lines[] = {
            "Viewport",
            "  Left click        select object (double-click: Materials Lab)",
            "  Left drag         move / rotate / resize (Edit palette mode)",
            "  Shift + drag      move up-down / roll / stretch height",
            "  Right drag        orbit camera      Middle drag   pan",
            "  Mouse wheel       zoom",
            "",
            "Keyboard",
            "  R / F5   render          Esc       stop render",
            "  Q W E    move/rotate/resize mode",
            "  M  Materials Lab    T  Terrain Editor    A  Attributes",
            "  L  land on surface  Del  delete   Ctrl+D  duplicate",
            "  Tab      next object     Space     wireframe over render",
            "  G        ghost: keep old render dimmed after edits",
            "  1-4      camera/top/front/side views    Home  reset camera",
            "  Arrows   orbit camera",
            "  Ctrl+Z / Ctrl+Y undo/redo    Ctrl+N/O/S new/open/save",
            "  O  render options   Ctrl+R  render to file   Ctrl+E  save PNG",
            "  F1       this help       K         shortcut menu",
        };
        int yy = y + 50;
        for (auto l : lines) {
            g.text(x + 24, yy, l, l[0] == ' ' ? C::TEXT : C::HI);
            yy += 20;
        }
    }

    void drawBottomBar() {
        g.inset(6, 772, SW - 12, 22, RGB(30, 29, 27));
        std::string msg = ui.hint;
        uint32_t col = C::HI;
        if (msg.empty() && !statusMsg.empty() && SDL_GetTicks() - statusT < 5000) { msg = statusMsg; col = C::TEXT; }
        if (msg.empty()) { msg = "Hover over any control to learn what it does."; col = C::DIM; }
        g.text(14, 779, msg.substr(0, 120), col);
        char buf[96];
        std::snprintf(buf, sizeof buf, "%d objects  %s", (int)scene.objs.size(),
                      hasSel() ? scene.objs[sel].name.substr(0, 20).c_str() : "");
        g.text(SW - 14 - Gfx::textW(buf), 779, buf, C::DIM);
    }

    // ------------------------------------------------------------ dialogs
    void openMaterialLab() {
        if (!hasSel()) { setStatus("Select an object first"); return; }
        if (scene.objs[sel].type == OT_LIGHT) { openAttributes(); return; }
        dlg = DLG_MAT;
        dObj = sel;
        dMat = scene.objs[sel].mat;
        dMatRev++;
    }
    void openTerrainEditor() {
        if (!hasSel() || scene.objs[sel].type != OT_TERRAIN) { setStatus("Select a terrain first"); return; }
        Object& o = scene.objs[sel];
        dlg = DLG_TER;
        dObj = sel;
        tWork = std::make_shared<Heightmap>(*o.hm);
        tHeight = o.scl.y;
        tMapDirty = true;
        tRev++;
    }
    void openAttributes() {
        if (!hasSel()) { setStatus("Select an object first"); return; }
        pushUndo();
        dlg = DLG_ATTR;
        dObj = sel;
        nameBuf = scene.objs[sel].name;
        editingName = false;
    }
    void closeDialog(bool ok) {
        if (dlg == DLG_MAT && ok && dObj < (int)scene.objs.size()) {
            pushUndo();
            scene.objs[dObj].mat = dMat;
            dirty();
        }
        if (dlg == DLG_TER && ok && dObj < (int)scene.objs.size()) {
            pushUndo();
            tWork->rebuild();
            scene.objs[dObj].hm = std::make_shared<Heightmap>(*tWork);
            scene.objs[dObj].scl.y = tHeight;
            scene.objs[dObj].update();
            dirty();
        }
        if (dlg == DLG_ATTR) {
            if (editingName) { SDL_StopTextInput(win); editingName = false; }
            if (ok && dObj < (int)scene.objs.size()) scene.objs[dObj].name = nameBuf.empty() ? "Object" : nameBuf;
            else if (!ok) { undo(); }
        }
        if (dlg == DLG_RENDER) {
            if (!ok) {
                bool look = roBackup.aa != scene.render.aa || roBackup.depth != scene.render.depth ||
                            roBackup.shadows != scene.render.shadows || roBackup.exposure != scene.render.exposure;
                scene.render = roBackup;
                if (look) dirty();
            }
            scene.render.clampAll();
        }
        matR.cancel();
        terR.cancel();
        dlg = DLG_NONE;
        tWork.reset();
    }

    int dlgX = 0, dlgY = 0, dlgW = 0, dlgH = 0;
    // hide queued text that lies under a panel drawn later (text is drawn on top of the framebuffer)
    void occludeText(int x, int y, int w, int h, size_t upto, float dim) {
        std::vector<TextCmd> keep;
        for (size_t i = 0; i < g.texts.size(); i++) {
            TextCmd t = g.texts[i];
            if (i < upto) {
                float tw = Gfx::textW(t.s, t.scale), th = 8 * t.scale;
                if (t.x < x + w && t.x + tw > x && t.y < y + h && t.y + th > y) continue;
                if (dim < 1.f) t.col = shadec(t.col, dim);
            }
            keep.push_back(t);
        }
        g.texts.swap(keep);
    }
    void dialogFrame(int x, int y, int w, int h, const char* title, const std::string& sub) {
        dlgX = x; dlgY = y; dlgW = w; dlgH = h;
        g.blend(x + 6, y + 6, w, h, 0xFF000000, 0.5f);
        g.metalPanel(x, y, w, h);
        g.vgrad(x + 3, y + 3, w - 6, 22, RGB(60, 56, 50), RGB(34, 32, 30));
        g.textEmboss(x + 12, y + 10, title, C::HI);
        g.textShadow(x + w - 12 - Gfx::textW(sub), y + 10, sub, C::DIM);
    }

    void drawMaterialLab() {
        int x = 250, y = 140, w = 780, h = 500;
        Object& ob = scene.objs[dObj];
        dialogFrame(x, y, w, h, "MATERIALS LAB", ob.name);
        bool cloud = ob.type == OT_CLOUD;
        g.inset(x + 20, y + 36, 220, 220, C::DARK);
        g.blit(matImg, x + 20, y + 36);
        // texture type
        if (pill("<", x + 20, y + 266, 26, 18, false, "Previous texture type")) { dMat.tex = (dMat.tex + TX_COUNT - 1) % TX_COUNT; dMatRev++; }
        if (pill(">", x + 214, y + 266, 26, 18, false, "Next texture type")) { dMat.tex = (dMat.tex + 1) % TX_COUNT; dMatRev++; }
        g.inset(x + 50, y + 266, 160, 18, C::DARK);
        g.textCenter(x + 130, y + 271, std::string("Texture: ") + texTypeName(dMat.tex), C::HI);
        if (wheel("Texture Scale", x + 20, y + 292, 220, &dMat.texScale, 0.05f, cloud ? 200.f : 10.f,
                  dMat.tex == TX_IMAGE ? "How many times the picture repeats (bigger = smaller picture)"
                                       : "Size of the texture pattern (bigger = finer detail)"))
            dMatRev++;
        const char* ca = "Color A", *cb = "Color B", *cc = "Color C";
        const char *ha = "Main color", *hb = "Second color", *hc = "Third color";
        if (dMat.tex == TX_ALTITUDE) { ha = "Lowland color (grass)"; hb = "Peak color (snow)"; hc = "Rock / cliff color"; }
        if (dMat.tex == TX_LAVA) { hc = "Glowing lava color"; }
        if (cloud) { ha = "Cloud color"; hb = "Cloud shadow color"; }
        auto mc = [this] { dMatRev++; };
        if (dMat.tex == TX_IMAGE) {
            g.inset(x + 20, y + 330, 220, 20, C::DARK);
            std::string fn = dMat.image ? baseOf(dMat.imagePath) : dMat.imagePath.empty() ? "No picture yet" : "Missing: " + baseOf(dMat.imagePath);
            if (fn.size() > 26) fn = fn.substr(0, 12) + ".." + fn.substr(fn.size() - 12);
            g.text(x + 26, y + 336, fn, dMat.image ? C::TEXT : C::HI);
            if (dMat.image) {
                char dim[48];
                std::snprintf(dim, sizeof dim, "%d x %d pixels", dMat.image->w, dMat.image->h);
                g.text(x + 20, y + 357, dim, C::DIM);
            }
            static const char* mh[TM_COUNT] = {"Wrap: pick automatically from the object's shape",
                                               "Wrap: project from six sides (cubes, pyramids)",
                                               "Wrap: project straight down (terrain, discs)",
                                               "Wrap: around like a globe (spheres, stones)",
                                               "Wrap: around the sides (cylinders, cones, tori)"};
            for (int i = 0; i < TM_COUNT; i++)
                if (pill(texMapName(i), x + 20 + i * 44, y + 382, 42, 20, dMat.mapping == i, mh[i])) { dMat.mapping = i; dMatRev++; }
        } else {
            swatch(ca, x + 20, y + 330, 220, 20, &dMat.c1, mc, ha);
            swatch(cb, x + 20, y + 356, 220, 20, &dMat.c2, mc, hb);
            swatch(cc, x + 20, y + 382, 220, 20, &dMat.c3, mc, hc);
        }
        if (pill("Import Image...", x + 20, y + 410, 220, 22, dMat.tex == TX_IMAGE,
                 "Use a picture from your computer (PNG, JPG, WebP, BMP...) as this surface"))
            openDialog(5);

        // presets
        g.textShadow(x + 262, y + 36, "PRESETS", C::DIM);
        const auto& ps = materialPresets();
        for (int i = 0; i < (int)ps.size(); i++) {
            float tx = x + 262 + (i % 4) * 70, ty = y + 50 + (i / 4) * 70;
            static std::string hs[32];
            hs[i] = "Preset: " + ps[i].name;
            if (tile(ID("mp", i), matThumbs[i], tx, ty, hs[i].c_str(), dMat.name == ps[i].name)) {
                float keepScale = dMat.texScale;
                dMat = ps[i];
                if (cloud) { dMat.transp = std::max(0.2f, dMat.transp); dMat.texScale = keepScale; }
                dMatRev++;
            }
        }
        g.textShadow(x + 262, y + 336, std::string("Material: ") + dMat.name, C::TEXT);

        // parameters
        struct P { const char* l; float* v; float lo, hi; const char* h; };
        P params[10] = {{"Diffuse", &dMat.diffuse, 0, 1.5f, "How strongly the surface takes direct light"},
                        {"Ambient", &dMat.ambient, 0, 1.5f, "How much sky light fills the shadows"},
                        {"Specular", &dMat.specular, 0, 2, "Strength of the shiny highlight"},
                        {"Shininess", &dMat.shininess, 2, 500, "Tightness of the highlight"},
                        {"Metallic", &dMat.metallic, 0, 1, "Tints highlights and reflections with the color"},
                        {"Reflection", &dMat.reflect, 0, 1, "Mirror reflection"},
                        {cloud ? "Coverage" : "Transparency", &dMat.transp, 0, 1,
                         cloud ? "How much of the sky the clouds cover" : "See-through amount"},
                        {"Refraction", &dMat.ior, 1, 2.5f, "Index of refraction (glass 1.5, water 1.33)"},
                        {"Bump", &dMat.bump, 0, 2, "Surface roughness / waves"},
                        {"Glow", &dMat.emit, 0, 5, "Self-illumination"}};
        for (int i = 0; i < 10; i++)
            if (wheel(params[i].l, x + 560, y + 40 + i * 36, 200, params[i].v, params[i].lo, params[i].hi, params[i].h))
                dMatRev++;
        if (pill("OK", x + w - 190, y + h - 34, 80, 22, true, "Apply this material (Enter)")) closeDialog(true);
        if (pill("Cancel", x + w - 100, y + h - 34, 80, 22, false, "Discard changes (Esc)")) closeDialog(false);
    }

    void rebuildTerrainMap() {
        const Heightmap& hm = *tWork;
        tMap = Img(hm.n, hm.n);
        for (int j = 0; j < hm.n; j++)
            for (int i = 0; i < hm.n; i++) {
                float h = hm.get(i, j);
                float hx = hm.get(std::min(i + 1, hm.n - 1), j) - hm.get(std::max(i - 1, 0), j);
                float hz = hm.get(i, std::min(j + 1, hm.n - 1)) - hm.get(i, std::max(j - 1, 0));
                float shade = clampf(0.9f + (-hx + -hz) * hm.n * 0.12f, 0.6f, 1.15f);
                float v = (20.f + h * 225.f) * shade;
                tMap.px[(size_t)j * hm.n + i] = RGB((int)(v * 0.98f), (int)v, (int)(v * 1.04f));
            }
        tMapDirty = false;
    }

    void terrainOp(const char* name) {
        Heightmap& hm = *tWork;
        std::string n = name;
        tSeed++;
        if (n == "Flat") terrain::flat(hm, 0.1f);
        else if (n == "Fractal") terrain::fractal(hm, tSeed);
        else if (n == "Mountains") terrain::mountains(hm, tSeed);
        else if (n == "Ridges") terrain::ridges(hm, tSeed);
        else if (n == "Canyon") terrain::canyon(hm, tSeed);
        else if (n == "Volcano") terrain::volcano(hm, tSeed);
        else if (n == "Dunes") terrain::dunes(hm, tSeed);
        else if (n == "Erode") terrain::erode(hm, tSeed, hm.n * hm.n);
        else if (n == "Crater") terrain::crater(hm, tSeed);
        else if (n == "Terraces") terrain::terraces(hm, 7);
        else if (n == "Smooth") terrain::smoothen(hm);
        else if (n == "Sharpen") terrain::sharpen(hm);
        else if (n == "Raise") terrain::raise(hm, 0.05f);
        else if (n == "Lower") terrain::raise(hm, -0.05f);
        else if (n == "Invert") terrain::invert(hm);
        else if (n == "Edge Fade") terrain::edgeFade(hm);
        else if (n == "Add Noise") terrain::addNoise(hm, tSeed);
        else if (n == "Normalize") terrain::normalize(hm);
        tMapDirty = true;
        tRev++;
    }

    void drawTerrainEditor() {
        int x = 190, y = 110, w = 900, h = 580;
        Object& ob = scene.objs[dObj];
        dialogFrame(x, y, w, h, "TERRAIN EDITOR", ob.name);
        if (tMapDirty) rebuildTerrainMap();
        int mx = x + 20, my = y + 36, ms = 420;
        g.inset(mx, my, ms, ms, C::DARK);
        g.blitScaled(tMap, mx, my, ms, ms);
        bool overMap = hover(mx, my, ms, ms);
        uintptr_t mid = ID("termap");
        if (overMap) {
            ui.hint = "Paint: left drag raises the land, right drag lowers it. Wheel changes the brush size.";
            if (ui.pressed[1] || ui.pressed[3]) ui.active = mid;
            if (ui.wheel != 0) tBrushSize = clampf(tBrushSize * std::pow(1.15f, ui.wheel), 0.01f, 0.4f);
            g.clip(mx, my, ms, ms);
            g.ring(ui.mx, ui.my, tBrushSize * ms, 1.2f, C::HI, 0.9f);
            g.noclip();
        }
        if (ui.active == mid && (ui.down[1] || ui.down[3])) {
            float u = (ui.mx - mx) / ms, v = (ui.my - my) / ms;
            float amt = tBrushStr * 0.012f * (ui.down[3] ? -1.f : 1.f);
            terrain::brush(*tWork, u, v, tBrushSize, amt);
            tMapDirty = true;
            tRev++;
        }
        // generator / filter buttons
        static const char* ops[18] = {"Flat", "Fractal", "Mountains", "Ridges", "Canyon", "Volcano",
                                      "Dunes", "Erode", "Crater", "Terraces", "Smooth", "Sharpen",
                                      "Raise", "Lower", "Invert", "Edge Fade", "Add Noise", "Normalize"};
        static const char* oh[18] = {"Start from a flat plain", "Classic fractal landscape (click again for a new one)",
                                     "Ridged mountain range with a central massif", "Sharp ridges everywhere",
                                     "Mesa canyons carved by rivers", "A volcano with a crater",
                                     "Wind-blown sand dunes", "Hydraulic erosion: rain carves gullies",
                                     "Add an impact crater", "Cut the land into terraces", "Soften the land",
                                     "Sharpen detail", "Raise everything", "Lower everything", "Turn mountains into valleys",
                                     "Fade the edges down to zero", "Add fine noise", "Stretch heights to the full range"};
        g.textShadow(x + 462, y + 36, "GENERATE & FILTER", C::DIM);
        for (int i = 0; i < 18; i++) {
            float bx = x + 462 + (i % 2) * 100, by = y + 50 + (i / 2) * 26;
            if (pill(ops[i], bx, by, 94, 22, false, oh[i])) terrainOp(ops[i]);
        }
        wheel("Brush Size", x + 462, y + 296, 194, &tBrushSize, 0.01f, 0.4f, "Painting brush radius");
        wheel("Brush Strength", x + 462, y + 330, 194, &tBrushStr, 0.05f, 1.f, "Painting brush strength");
        if (wheel("Height", x + 462, y + 364, 194, &tHeight, 0.5f, 200.f, "Height of the terrain in world units", "%.1f")) tRev++;
        g.textShadow(x + 462, y + 400, "RESOLUTION", C::DIM);
        const int res[4] = {64, 128, 256, 512};
        for (int i = 0; i < 4; i++) {
            std::string l = std::to_string(res[i]);
            if (pill(l.c_str(), x + 462 + i * 49, y + 414, 46, 18, tWork->n == res[i], "Grid resolution of the height map")) {
                terrain::resample(*tWork, res[i]);
                tMapDirty = true;
                tRev++;
            }
        }
        // 3D preview
        int px = x + 670, py = y + 36;
        g.textShadow(px, py - 0, "PREVIEW", C::DIM);
        g.inset(px, py + 14, 220, 165, C::DARK);
        g.blit(terImg, px, py + 14);
        uintptr_t pid = ID("terprev");
        if (hover(px, py + 14, 220, 165)) {
            ui.hint = "Drag to spin the preview";
            if (ui.pressed[1]) ui.active = pid;
        }
        if (ui.active == pid && ui.down[1] && ui.mx != ui.pmx) { tYaw -= (ui.mx - ui.pmx) * 0.6f; tRev++; }
        char buf[64];
        std::snprintf(buf, sizeof buf, "Grid %d x %d", tWork->n, tWork->n);
        g.text(px, py + 190, buf, C::TEXT);
        g.text(px, py + 206, "Generators make a new", C::DIM);
        g.text(px, py + 218, "variation on every click.", C::DIM);
        g.text(px, py + 238, "Left paint: raise", C::DIM);
        g.text(px, py + 250, "Right paint: lower", C::DIM);
        if (pill("OK", x + w - 190, y + h - 34, 80, 22, true, "Apply the new terrain (Enter)")) closeDialog(true);
        if (pill("Cancel", x + w - 100, y + h - 34, 80, 22, false, "Discard changes (Esc)")) closeDialog(false);
    }

    // ------------------------------------------------------------ render options
    void frameRect(int& fx, int& fy, int& fw, int& fh) const {
        const RenderOpts& r = scene.render;
        float ao = (float)r.width / r.height, av = (float)VW / VH;
        if (ao >= av) { fw = VW; fh = (int)std::lround(VW / ao); }
        else { fh = VH; fw = (int)std::lround(VH * ao); }
        fx = VX + (VW - fw) / 2;
        fy = VY + (VH - fh) / 2;
    }
    void drawOutputFrame() {
        if (!scene.render.frame && dlg != DLG_RENDER) return;
        int fx, fy, fw, fh;
        frameRect(fx, fy, fw, fh);
        if (fw >= VW - 2 && fh >= VH - 2) return;  // same shape as the viewport
        if (fy > VY) { g.blend(VX, VY, VW, fy - VY, 0xFF000000, 0.55f); g.blend(VX, fy + fh, VW, VY + VH - fy - fh, 0xFF000000, 0.55f); }
        if (fx > VX) { g.blend(VX, VY, fx - VX, VH, 0xFF000000, 0.55f); g.blend(fx + fw, VY, VX + VW - fx - fw, VH, 0xFF000000, 0.55f); }
        g.rect(fx, fy, fw, fh, RGB(236, 206, 140));
        char buf[48];
        std::snprintf(buf, sizeof buf, "%d x %d", scene.render.width, scene.render.height);
        g.textShadow(fx + fw - 8 - Gfx::textW(buf), fy + fh - 14, buf, RGB(236, 206, 140));
    }
    void openRenderOptions() {
        if (dlg != DLG_NONE) return;
        roBackup = scene.render;
        dlg = DLG_RENDER;
        dObj = -1;
    }
    void stopRenders() {
        bool any = mainR.running() || fileActive;
        mainR.cancel();
        if (fileActive) fileR.cancel();
        if (any) setStatus("Render stopped");
    }
    void startFileRender(const std::string& path) {
        RenderOpts& r = scene.render;
        r.clampAll();
        filePath = withExt(path, "png");
        fileW = r.width;
        fileH = r.height;
        fileR.start(scene, fileW, fileH, true, 1, frameScaleFor(fileW, fileH, VW, VH));
        fileActive = true;
        setStatus("Rendering " + std::to_string(fileW) + " x " + std::to_string(fileH) + " to " + filePath + "...");
    }
    void updateFileRender() {
        if (!fileActive || fileR.running()) return;
        fileActive = false;
        if (!fileR.finished()) { setStatus("File render stopped"); return; }
        std::vector<uint32_t> px((size_t)fileW * fileH);
        fileR.copyTo(px.data());
        char t[32];
        std::snprintf(t, sizeof t, " (%.1fs)", fileR.elapsed());
        if (writePNG(filePath, px.data(), fileW, fileH))
            setStatus("Saved " + std::to_string(fileW) + " x " + std::to_string(fileH) + " render to " + filePath + t);
        else setStatus("Could not write " + filePath);
    }
    void drawRenderOptions() {
        int x = 330, y = 130, w = 620, h = 500;
        dialogFrame(x, y, w, h, "RENDER OPTIONS", "Saved with the scene");
        RenderOpts& r = scene.render;
        bool look = false;  // changes that alter how the image looks
        // ---- image size
        g.textShadow(x + 20, y + 40, "IMAGE SIZE", C::HI);
        g.text(x + 120, y + 40, "for Save PNG, Export and Render to File", C::DIM);
        struct Preset { const char* name; int w, h; };
        static const Preset ps[8] = {{"Viewport", VW, VH},     {"HD 720p", 1280, 720},  {"Full HD", 1920, 1080},
                                     {"QHD 1440p", 2560, 1440}, {"4K UHD", 3840, 2160}, {"Square", 1080, 1080},
                                     {"Portrait", 1080, 1350},  {"Phone", 1080, 1920}};
        for (int i = 0; i < 8; i++) {
            float px = x + 20 + (i % 4) * 146, py = y + 58 + (i / 4) * 40;
            bool on = r.width == ps[i].w && r.height == ps[i].h;
            char hint[64];
            std::snprintf(hint, sizeof hint, "Set the image size to %d x %d", ps[i].w, ps[i].h);
            if (pill(ps[i].name, px, py, 140, 18, on, hint)) { r.width = ps[i].w; r.height = ps[i].h; }
            char dim[24];
            std::snprintf(dim, sizeof dim, "%d x %d", ps[i].w, ps[i].h);
            g.textCenter(px + 70, py + 22, dim, on ? C::HI : C::DIM);
        }
        float fw = (float)r.width, fh = (float)r.height;
        bool sz = scrub("Width", x + 20, y + 146, 160, &fw, 4.f, 901, "%.0f px");
        sz |= scrub("Height", x + 190, y + 146, 160, &fh, 4.f, 902, "%.0f px");
        if (sz) { r.width = (int)std::lround(fw); r.height = (int)std::lround(fh); r.clampAll(); }
        if (pill("Swap", x + 360, y + 147, 70, 16, false, "Swap width and height (landscape / portrait)")) std::swap(r.width, r.height);
        if (pill("Frame", x + 440, y + 147, 70, 16, r.frame,
                 "Show the image's frame in the viewport so you can compose the shot")) r.frame = !r.frame;
        char info[96];
        double mp = (double)r.width * r.height / 1e6;
        std::snprintf(info, sizeof info, "%.1f megapixels   aspect %.2f : 1", mp, (double)r.width / r.height);
        g.text(x + 20, y + 174, info, C::TEXT);
        groove(x + 20, y + 192, w - 40);
        // ---- quality
        g.textShadow(x + 20, y + 204, "QUALITY", C::HI);
        g.textShadow(x + 20, y + 228, "Anti-aliasing", C::DIM);
        static const char* aan[4] = {"Off", "Normal", "Fine", "Super"};
        static const char* aah[4] = {"No anti-aliasing: fastest, jagged edges",
                                     "Smooth high-contrast edges with 4-8 extra samples",
                                     "Smooth all edges and fine texture with 8-16 samples",
                                     "16 samples on every pixel: slowest, cleanest (about 10-17x longer)"};
        for (int i = 0; i < 4; i++)
            if (pill(aan[i], x + 140 + i * 92, y + 224, 86, 18, r.aa == i, aah[i])) { r.aa = i; if (i) lastAA = i; }
        float depth = (float)r.depth;
        if (wheel("Reflection depth", x + 20, y + 256, 280, &depth, 1, 12,
                  "How many times rays bounce between mirrors and glass. More = deeper reflections, slower", "%.0f")) {
            int d = (int)std::lround(depth);
            if (d != r.depth) { r.depth = d; look = true; }
        }
        if (wheel("Exposure", x + 320, y + 256, 280, &r.exposure, 0.25f, 4.f,
                  "Brighten or darken the whole image", "%.2f"))
            look = true;
        if (pill("Shadows", x + 20, y + 296, 100, 18, r.shadows, "Cast shadows from the sun, moon and lights")) {
            r.shadows = !r.shadows;
            look = true;
        }
        if (pill("Reset", x + 130, y + 296, 100, 18, false, "Restore the default quality settings")) {
            RenderOpts d;
            r.aa = d.aa; r.depth = d.depth; r.shadows = d.shadows; r.exposure = d.exposure;
            look = true;
        }
        g.text(x + 20, y + 326, "Quality settings apply to the viewport render as well.", C::DIM);
        groove(x + 20, y + 344, w - 40);
        // ---- render to file
        g.textShadow(x + 20, y + 356, "SAVING", C::HI);
        g.text(x + 20, y + 378, "PNGs are saved at the size above: the framed view is rendered at full", C::DIM);
        g.text(x + 20, y + 392, "size in the background. Keep working while it runs; Stop or Esc cancels.", C::DIM);
        if (pill(fileActive ? "Rendering..." : "Render to File...", x + 20, y + 414, 200, 24, true,
                 "Choose where to save, then render at the size above (Ctrl+R)", !fileActive)) {
            if (!fileActive) { closeDialog(true); openDialog(4); return; }
        }
        if (fileActive) {
            g.inset(x + 232, y + 422, 200, 8, C::DARK);
            g.vgrad(x + 232, y + 422, (int)(200 * fileR.progress()), 8, RGB(250, 200, 120), RGB(150, 90, 30));
        }
        if (look) dirty();
        if (pill("OK", x + w - 190, y + h - 34, 80, 22, true, "Keep these settings (Enter)")) closeDialog(true);
        if (pill("Cancel", x + w - 100, y + h - 34, 80, 22, false, "Restore the previous settings (Esc)")) closeDialog(false);
    }

    void drawAttributes() {
        int x = 420, y = 190, w = 440, h = 330;
        Object& o = scene.objs[dObj];
        dialogFrame(x, y, w, h, "OBJECT ATTRIBUTES", objTypeName(o.type));
        g.textShadow(x + 20, y + 44, "Name", C::DIM);
        uintptr_t nid = ID("namefield");
        if (behave(nid, x + 90, y + 38, 330, 20, "Click to rename the object") && !editingName) {
            editingName = true;
            SDL_StartTextInput(win);
        }
        g.inset(x + 90, y + 38, 330, 20, editingName ? RGB(40, 52, 70) : C::DARK);
        std::string shown = nameBuf + ((editingName && (SDL_GetTicks() / 500) % 2) ? "_" : "");
        g.text(x + 96, y + 44, shown.substr(0, 40), C::TEXT);
        bool ch = false;
        const char* rn[3] = {"Position", "Rotation", "Size"};
        V3* rv[3] = {&o.pos, &o.rot, &o.scl};
        float sp[3] = {0.05f, 0.5f, 0.02f};
        for (int r = 0; r < 3; r++) {
            g.textShadow(x + 20, y + 80 + r * 30, rn[r], C::DIM);
            const char* ax[3] = {"X", "Y", "Z"};
            for (int a = 0; a < 3; a++) ch |= scrub(ax[a], x + 100 + a * 110, y + 75 + r * 30, 104, &(*rv[r])[a], sp[r], r * 3 + a);
        }
        if (o.type == OT_LIGHT) {
            swatch("Light Color", x + 20, y + 180, 180, 20, &o.lightColor, [this] { dirty(); }, "Color of the light");
            ch |= wheel("Power", x + 220, y + 176, 200, &o.lightPower, 0, 10, "Light intensity");
        }
        if (pill("Reset Rotation", x + 20, y + 220, 130, 20)) { o.rot = V3(0); ch = true; }
        if (pill("Uniform Size", x + 160, y + 220, 130, 20, false, "Make all three size values equal")) {
            float m = (o.scl.x + o.scl.y + o.scl.z) / 3.f;
            o.scl = V3(m);
            ch = true;
        }
        if (ch) { o.update(); dirty(); }
        if (pill("OK", x + w - 190, y + h - 34, 80, 22, true, "Keep changes (Enter)")) closeDialog(true);
        if (pill("Cancel", x + w - 100, y + h - 34, 80, 22, false, "Undo changes (Esc)")) closeDialog(false);
    }

    // ------------------------------------------------------------ files
    struct FileReq { App* app; int op; };
    static void SDLCALL fileCb(void* ud, const char* const* list, int) {
        FileReq* rq = (FileReq*)ud;
        App* app = rq->app;
        int op = rq->op;
        delete rq;
        std::lock_guard<std::mutex> lk(app->fmtx);
        if (!list) app->fileResults.push_back({-op, SDL_GetError()});
        else if (list[0]) app->fileResults.push_back({op, list[0]});
    }
    void openDialog(int op) {
        if ((op == 3 || op == 4) && fileActive) { setStatus("A PNG is already being rendered - wait for it or press Stop."); return; }
        static const SDL_DialogFileFilter sceneF[] = {{"Mirador 3D scene", "mir"}};
        static const SDL_DialogFileFilter pngF[] = {{"PNG image", "png"}};
        FileReq* rq = new FileReq{this, op};
        std::string home = homeDir();
        static const SDL_DialogFileFilter imgF[] = {{"Pictures", texImagePatterns()}};
        if (op == 1) SDL_ShowOpenFileDialog(fileCb, rq, win, sceneF, 1, home.c_str(), false);
        else if (op == 5) SDL_ShowOpenFileDialog(fileCb, rq, win, imgF, 1, home.c_str(), false);
        else if (op == 2) SDL_ShowSaveFileDialog(fileCb, rq, win, sceneF, 1, scenePath.empty() ? (home + "/landscape.mir").c_str() : scenePath.c_str());
        else {
            char buf[64];
            std::snprintf(buf, sizeof buf, "/render-%dx%d.png", scene.render.width, scene.render.height);
            SDL_ShowSaveFileDialog(fileCb, rq, win, pngF, 1, (home + buf).c_str());
        }
    }
    static std::string homeDir() {
        const char* h = std::getenv("HOME");
        return h ? h : ".";
    }
    static std::string dirOf(const std::string& p) {
        size_t k = p.find_last_of('/');
        return k == std::string::npos ? std::string(".") : p.substr(0, k);
    }
    static std::string baseOf(const std::string& p) {
        size_t k = p.find_last_of('/');
        return k == std::string::npos ? p : p.substr(k + 1);
    }
    static std::string withExt(std::string p, const char* ext) {
        std::string e = std::string(".") + ext;
        if (p.size() < e.size() || p.compare(p.size() - e.size(), e.size(), e) != 0) p += e;
        return p;
    }
    void handleFile(int op, const std::string& path) {
        if (op == 1) {
            Scene s;
            std::string err;
            if (loadScene(s, path, err)) {
                std::vector<std::string> missing;
                resolveTextures(s, dirOf(path), missing);
                pushUndo();
                scene = s;
                sel = -1;
                scenePath = path;
                dirty();
                if (missing.empty()) setStatus("Opened " + path);
                else setStatus("Opened " + path + " - missing picture: " + missing[0] +
                               (missing.size() > 1 ? " (+" + std::to_string(missing.size() - 1) + " more)" : ""));
            } else setStatus("Could not open: " + err);
        } else if (op == 2) {
            std::string p = withExt(path, "mir");
            if (saveScene(scene, p)) { scenePath = p; setStatus("Saved " + p); }
            else setStatus("Could not save " + p);
        } else if (op == 5) {
            std::string err;
            auto img = loadTexImage(path, err);
            if (!img) { setStatus("Could not import " + path + ": " + err); return; }
            if (dlg != DLG_MAT) { setStatus("Open the Materials Lab first, then import a picture"); return; }
            if (dMat.tex != TX_IMAGE) {
                Material plain;  // e.g. Chrome or Glass would hide the picture
                dMat.diffuse = plain.diffuse; dMat.ambient = plain.ambient; dMat.specular = plain.specular;
                dMat.shininess = plain.shininess; dMat.metallic = 0; dMat.reflect = 0; dMat.transp = 0;
                dMat.emit = 0; dMat.bump = 0; dMat.texScale = 1;
            }
            dMat.tex = TX_IMAGE;
            dMat.image = img;
            dMat.imagePath = path;
            dMat.name = "Image " + baseOf(path);
            dMatRev++;
            setStatus("Imported " + baseOf(path) + " (" + std::to_string(img->w) + " x " + std::to_string(img->h) + ")");
        } else if (op == 3 || op == 4) {
            // PNGs are always saved at the image size from Render Options. If the finished viewport
            // render already is that image, write it straight away; otherwise render it at that size.
            scene.render.clampAll();
            bool current = mainHas && mainR.finished() && !mainR.running() && rev == mainRev;
            if (current && scene.render.width == VW && scene.render.height == VH) {
                std::string p = withExt(path, "png");
                if (writePNG(p, mainImg.px.data(), VW, VH)) setStatus("Saved " + std::to_string(VW) + " x " + std::to_string(VH) + " PNG to " + p);
                else setStatus("Could not write " + p);
            } else startFileRender(path);
        }
    }
    void processFiles() {
        std::vector<std::pair<int, std::string>> res;
        {
            std::lock_guard<std::mutex> lk(fmtx);
            res.swap(fileResults);
        }
        for (auto& r : res) {
            if (r.first > 0) handleFile(r.first, r.second);
            else {
                // no file chooser available: fall back to fixed files in the home folder
                int op = -r.first;
                std::string home = homeDir();
                if (op == 5) { setStatus("No file chooser is available to pick a picture"); continue; }
                if (op == 1) handleFile(1, home + "/landscape.mir");
                else if (op == 2) handleFile(2, home + "/landscape.mir");
                else {
                    char buf[64];
                    std::snprintf(buf, sizeof buf, "/mirador-%ld.png", (long)std::time(nullptr));
                    handleFile(op == 4 ? 4 : 3, home + buf);
                }
            }
        }
    }

    // ------------------------------------------------------------ events
    void handleKey(const SDL_KeyboardEvent& e) {
        SDL_Keycode k = e.key;
        bool ctrl = (e.mod & SDL_KMOD_CTRL) != 0, shift = (e.mod & SDL_KMOD_SHIFT) != 0;
        if (editingName) {
            if (k == SDLK_BACKSPACE && !nameBuf.empty()) {
                while (!nameBuf.empty() && (nameBuf.back() & 0xC0) == 0x80) nameBuf.pop_back();
                if (!nameBuf.empty()) nameBuf.pop_back();
            } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_ESCAPE) {
                editingName = false;
                SDL_StopTextInput(win);
            }
            return;
        }
        if (pk) { if (k == SDLK_ESCAPE || k == SDLK_RETURN) pk = false; return; }
        if (keysMenu && !dlg) {
            keysMenu = false;
            if (k == SDLK_ESCAPE || k == SDLK_K) return;
        }
        if (dlg) {
            if (k == SDLK_ESCAPE) closeDialog(false);
            else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) closeDialog(true);
            return;
        }
        if (ctrl) {
            switch (k) {
                case SDLK_Z: if (shift) redo(); else undo(); break;
                case SDLK_Y: redo(); break;
                case SDLK_S: openDialog(2); break;
                case SDLK_O: openDialog(1); break;
                case SDLK_N: newScene(); break;
                case SDLK_D: duplicateSel(); break;
                case SDLK_E: openDialog(3); break;
                case SDLK_R: if (!fileActive) openDialog(4); break;
                default: break;
            }
            return;
        }
        switch (k) {
            case SDLK_R: case SDLK_F5: if (mainR.running()) mainR.cancel(); else startRender(); break;
            case SDLK_O: openRenderOptions(); break;
            case SDLK_ESCAPE: if (mainR.running() || fileActive) stopRenders(); else if (showHelp) showHelp = false; else sel = -1; break;
            case SDLK_DELETE: case SDLK_BACKSPACE: deleteSel(); break;
            case SDLK_TAB: cycleSel(shift ? -1 : 1); break;
            case SDLK_SPACE: wireOver = !wireOver; break;
            case SDLK_G: ghost = !ghost; break;
            case SDLK_K: keysMenu = !keysMenu; break;
            case SDLK_LEFTBRACKET: rotateSel(1, shift ? -1.f : -15.f); break;
            case SDLK_RIGHTBRACKET: rotateSel(1, shift ? 1.f : 15.f); break;
            case SDLK_1: scene.cam.view = VIEW_CAMERA; dirty(); break;
            case SDLK_2: scene.cam.view = VIEW_TOP; dirty(); break;
            case SDLK_3: scene.cam.view = VIEW_FRONT; dirty(); break;
            case SDLK_4: scene.cam.view = VIEW_SIDE; dirty(); break;
            case SDLK_Q: editMode = 0; break;
            case SDLK_W: editMode = 1; break;
            case SDLK_E: editMode = 2; break;
            case SDLK_M: openMaterialLab(); break;
            case SDLK_T: openTerrainEditor(); break;
            case SDLK_A: openAttributes(); break;
            case SDLK_L: landSel(); break;
            case SDLK_F1: case SDLK_SLASH: showHelp = !showHelp; break;
            case SDLK_LEFT: orbit(-12, 0); break;
            case SDLK_RIGHT: orbit(12, 0); break;
            case SDLK_UP: orbit(0, 12); break;
            case SDLK_DOWN: orbit(0, -12); break;
            case SDLK_HOME:
                scene.cam.view = VIEW_CAMERA; scene.cam.yaw = 6; scene.cam.pitch = 6; scene.cam.dist = 55;
                scene.cam.target = {0, 7, -30};
                dirty();
                break;
            default: break;
        }
    }

    void pollEvents() {
        ui.pmx = ui.mx;
        ui.pmy = ui.my;
        for (int i = 0; i < 4; i++) ui.pressed[i] = ui.released[i] = false;
        ui.wheel = 0;
        ui.dbl = false;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (!testDir.empty()) {  // self-test: a real mouse or keyboard over the window must not interfere
                bool realInput = (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.which != INJ_ID) ||
                                 ((e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                                  e.button.which != INJ_ID) ||
                                 e.type == SDL_EVENT_MOUSE_WHEEL || e.type == SDL_EVENT_TEXT_INPUT ||
                                 ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && e.key.which != INJ_ID);
                if (realInput) continue;
            }
            SDL_ConvertEventToRenderCoordinates(ren, &e);
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_MOUSE_MOTION: ui.mx = e.motion.x; ui.my = e.motion.y; break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (e.button.button <= 3) {
                        ui.down[e.button.button] = true;
                        ui.pressed[e.button.button] = true;
                        if (e.button.button == 1 && e.button.clicks >= 2) ui.dbl = true;
                    }
                    ui.mx = e.button.x; ui.my = e.button.y;
                    ui.pmx = ui.mx; ui.pmy = ui.my;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (e.button.button <= 3) { ui.down[e.button.button] = false; ui.released[e.button.button] = true; }
                    break;
                case SDL_EVENT_MOUSE_WHEEL: ui.wheel += e.wheel.y; break;
                case SDL_EVENT_KEY_DOWN: handleKey(e.key); break;
                case SDL_EVENT_TEXT_INPUT:
                    if (editingName && nameBuf.size() < 40) nameBuf += e.text.text;
                    break;
                default: break;
            }
        }
    }

    // ------------------------------------------------------------ background renders
    void updateRenders() {
        uint64_t now = SDL_GetTicks();
        updateFileRender();
        if (mainHas && mainR.version() != mainVer) {
            mainVer = mainR.version();
            mainR.copyTo(mainImg.px.data());
            if (mainR.finished() && !mainR.running() && rev == mainRev) setStatus("Render complete");
        }
        if (rev != nanoRev && now - nanoT > 40) {
            nanoR.start(scene, NW, NH, false, 8);
            nanoRev = rev;
            nanoT = now;
        }
        if (nanoR.hasImage() && nanoR.version() != nanoVer) { nanoVer = nanoR.version(); nanoR.copyTo(nanoImg.px.data()); }
        if (dlg == DLG_MAT) {
            if (dMatRev != dMatRendered) {
                matR.start(materialScene(dMat), 220, 220, true, 8);
                dMatRendered = dMatRev;
            }
            if (matR.hasImage() && matR.version() != matVer) { matVer = matR.version(); matR.copyTo(matImg.px.data()); }
        }
        if (dlg == DLG_TER && tWork) {
            if (tRev != tRendered && now - terT > 60) {
                Scene s;
                s.sky = scene.sky;
                s.sky.cloudCover *= 0.5f;
                s.sky.fog = 0;
                Object t = scene.objs[dObj];
                auto hm = std::make_shared<Heightmap>(*tWork);
                hm->rebuild();
                t.hm = hm;
                float sx = std::max(1.f, (t.scl.x + t.scl.z) * 0.5f);
                t.pos = {0, 0, 0};
                t.rot = {0, 0, 0};
                t.scl = {10, 10 * tHeight / sx, 10};
                t.update();
                s.objs.push_back(t);
                Object gnd = makeObject(OT_GROUND, 1);
                gnd.pos.y = -0.02f;
                gnd.mat = materialPresets()[12];
                gnd.mat.c1 = {0.4f, 0.4f, 0.42f}; gnd.mat.c2 = {0.25f, 0.25f, 0.27f};
                gnd.update();
                s.objs.push_back(gnd);
                s.cam.target = {0, 2, 0}; s.cam.dist = 30; s.cam.pitch = 32; s.cam.yaw = tYaw; s.cam.fov = 45;
                terR.start(s, 220, 165, false, 4);
                tRendered = tRev;
                terT = now;
            }
            if (terR.hasImage() && terR.version() != terVer) { terVer = terR.version(); terR.copyTo(terImg.px.data()); }
        }
    }

    // ------------------------------------------------------------ frame
    void drawFrame() {
        g.texts.clear();
        ui.hint.clear();
        g.noclip();
        std::copy(stone.px.begin(), stone.px.end(), g.fb.begin());
        if (dlg != DLG_NONE || pk) keysMenu = false;
        bool menuClick = keysMenu && ui.pressed[1];
        ui.enabled = (dlg == DLG_NONE && !pk && !keysMenu);
        drawTitleBar();
        g.metalPanel(PX, PY, PW, PH);
        if (palette == 0) drawCreatePalette();
        else if (palette == 1) drawEditPalette();
        else drawSkyPalette();
        drawLeftPanel();
        drawViewport();
        if (keysMenu) {
            ui.enabled = true;
            ui.hint.clear();
            size_t mark = g.texts.size();
            drawKeysMenu(menuClick);
            occludeText(kmX, kmY, kmW, kmH, mark, 1.f);
        }
        if (dlg != DLG_NONE) {
            size_t mark = g.texts.size();
            g.blend(0, 0, SW, SH, 0xFF000000, 0.45f);
            ui.enabled = !pk;
            ui.hint.clear();
            if (dlg != DLG_RENDER && (dObj < 0 || dObj >= (int)scene.objs.size())) dlg = DLG_NONE;
            else if (dlg == DLG_MAT) drawMaterialLab();
            else if (dlg == DLG_TER) drawTerrainEditor();
            else if (dlg == DLG_ATTR) drawAttributes();
            else if (dlg == DLG_RENDER) drawRenderOptions();
            occludeText(dlgX, dlgY, dlgW, dlgH, mark, 0.55f);
        }
        if (pk) {
            ui.enabled = true;
            size_t mark = g.texts.size();
            drawPicker();
            occludeText(pkX, pkY, 210, 200, mark, 1.f);
        }
        drawBottomBar();
        if (!ui.down[1] && !ui.down[2] && !ui.down[3]) ui.active = 0;
    }

    void present() {
        SDL_UpdateTexture(tex, nullptr, g.fb.data(), SW * 4);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, nullptr, nullptr);
        for (auto& t : g.texts) {
            SDL_SetRenderDrawColor(ren, CR(t.col), CG(t.col), CB(t.col), 255);
            if (t.scale != 1.f) {
                SDL_SetRenderScale(ren, t.scale, t.scale);
                SDL_RenderDebugText(ren, t.x / t.scale, t.y / t.scale, t.s.c_str());
                SDL_SetRenderScale(ren, 1, 1);
            } else {
                SDL_RenderDebugText(ren, t.x, t.y, t.s.c_str());
            }
        }
        if (!shotPath.empty()) maybeScreenshot();
        SDL_RenderPresent(ren);
    }

    void maybeScreenshot() {
        if (shotFrames > 0) { shotFrames--; return; }
        if (shotWaitRender && mainR.running()) return;
        SDL_Surface* s = SDL_RenderReadPixels(ren, nullptr);
        if (s) {
            SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888);
            if (c) {
                std::vector<uint32_t> px((size_t)c->w * c->h);
                for (int y = 0; y < c->h; y++)
                    std::memcpy(&px[(size_t)y * c->w], (uint8_t*)c->pixels + (size_t)y * c->pitch, c->w * 4);
                writePNG(shotPath, px.data(), c->w, c->h);
                SDL_DestroySurface(c);
            }
            SDL_DestroySurface(s);
        }
        running = false;
    }

    void splash(const char* msg) {
        SDL_SetRenderDrawColor(ren, 34, 32, 30, 255);
        SDL_RenderClear(ren);
        SDL_SetRenderScale(ren, 3, 3);
        SDL_SetRenderDrawColor(ren, 236, 206, 140, 255);
        SDL_RenderDebugText(ren, (SW / 2 - 5.5f * 24) / 3, (SH / 2 - 40) / 3.f, "MIRADOR 3D");
        SDL_SetRenderScale(ren, 1, 1);
        SDL_SetRenderDrawColor(ren, 160, 156, 146, 255);
        SDL_RenderDebugText(ren, SW / 2 - std::strlen(msg) * 4.f, SH / 2 + 10, msg);
        SDL_RenderPresent(ren);
    }

    bool init() {
        if (!SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return false; }
        if (!SDL_CreateWindowAndRenderer("Mirador 3D", SW, SH, SDL_WINDOW_RESIZABLE, &win, &ren)) {
            std::fprintf(stderr, "Window: %s\n", SDL_GetError());
            return false;
        }
        SDL_SetWindowMinimumSize(win, SW / 2, SH / 2);
        SDL_SetRenderLogicalPresentation(ren, SW, SH, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetRenderVSync(ren, 1);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SW, SH);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
        splash("sculpting mountains, filling oceans...");
        SDL_PumpEvents();

        stone = makeStoneTexture(SW, SH);
        for (int t = 0; t < OT_COUNT; t++) icons.push_back(renderIcon(t));
        for (auto& m : materialPresets()) matThumbs.push_back(toImg(renderNow(materialScene(m), 60, 60, true), 60, 60));
        for (auto& k : skyPresets()) skyThumbs.push_back(toImg(renderNow(skyThumbScene(k), 62, 44, true), 62, 44));
        {
            Img ic = makeIconImage(64);
            SDL_Surface* s = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_ARGB8888, ic.px.data(), 64 * 4);
            if (s) { SDL_SetWindowIcon(win, s); SDL_DestroySurface(s); }
        }
        scene = defaultScene();
        return true;
    }

    static Img makeIconImage(int size) {
        Scene s = defaultScene();
        s.cam.target = {-4, 6, -26};
        s.cam.dist = 30;
        s.cam.fov = 50;
        s.objs.erase(std::remove_if(s.objs.begin(), s.objs.end(), [](const Object& o) { return o.type == OT_STONE; }), s.objs.end());
        return toImg(renderNow(s, size, size, true), size, size);
    }


    // ------------------------------------------------------------ scripted self-test (synthetic input)
    struct Step { int wait; std::function<void()> act; };
    std::vector<Step> test;
    size_t testIdx = 0;
    int testWait = 0, testFails = 0, testPass = 0;
    std::string testDir;
    void toWin(float lx, float ly, float& wx, float& wy) { SDL_RenderCoordinatesToWindow(ren, lx, ly, &wx, &wy); }
    // device id stamped on synthetic self-test input, so real mouse/keyboard input can be ignored
    static constexpr Uint32 INJ_ID = 0x4D495244u;
    void injMove(float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.which = INJ_ID;
        e.motion.windowID = SDL_GetWindowID(win);
        toWin(x, y, e.motion.x, e.motion.y);
        SDL_PushEvent(&e);
    }
    void injButton(int b, bool down, float x, float y) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.which = INJ_ID;
        e.button.windowID = SDL_GetWindowID(win);
        e.button.button = (Uint8)b;
        e.button.down = down;
        e.button.clicks = 1;
        toWin(x, y, e.button.x, e.button.y);
        SDL_PushEvent(&e);
    }
    void injKey(SDL_Keycode k, SDL_Keymod m = 0) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.which = INJ_ID;
        e.key.windowID = SDL_GetWindowID(win);
        e.key.key = k;
        e.key.mod = m;
        e.key.down = true;
        SDL_PushEvent(&e);
    }
    void injClick(float x, float y) { injMove(x, y); injButton(1, true, x, y); injButton(1, false, x, y); }
    void check(bool ok, const char* what) {
        std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
        if (ok) testPass++; else testFails++;
    }
    void screenOf(const V3& p, float& sx, float& sy) {
        Camera c = cam();
        c.camToScreen(c.toCam(p), VW, VH, sx, sy);
        sx += VX; sy += VY;
    }
    void buildSelfTest() {
        auto& T = test;
        static size_t n0;
        static V3 p0;
        static float sx, sy, haze0;
        static const void* hm0;
        T.push_back({5, [&] { n0 = scene.objs.size(); injClick(578, 63); }});
        T.push_back({3, [&] {
            check(scene.objs.size() == n0 + 1 && hasSel() && scene.objs[sel].type == OT_SPHERE, "Create palette: Sphere icon adds a selected sphere");
            p0 = scene.objs[sel].pos;
            screenOf(p0, sx, sy);
            injMove(sx, sy); injButton(1, true, sx, sy);
        }});
        for (int i = 1; i <= 6; i++) T.push_back({1, [&, i] { injMove(sx + i * 10, sy); }});
        T.push_back({1, [&] { injButton(1, false, sx + 60, sy); }});
        T.push_back({2, [&] {
            check(hasSel() && scene.objs[sel].pos.x > p0.x + 0.5f, "Viewport: dragging a selected object moves it");
            check(!undoS.empty(), "Viewport: drag records an undo step");
            injKey(SDLK_R);
        }});
        T.push_back({3, [&] { check(mainR.running() || mainR.finished(), "Key R starts a render"); }});
        T.push_back({1, [&] {
            if (mainR.running()) { testIdx--; return; }
            check(mainR.finished() && rev == mainRev, "Render finishes");
            injClick(276, 13);
        }});
        T.push_back({2, [&] { check(palette == 1, "Tab EDIT opens the Edit palette"); n0 = scene.objs.size(); injClick(502, 66); }});
        T.push_back({2, [&] { check(scene.objs.size() == n0 - 1, "Edit palette: Delete removes the object"); injKey(SDLK_Z, SDL_KMOD_CTRL); }});
        T.push_back({2, [&] { check(scene.objs.size() == n0, "Ctrl+Z restores it"); sel = (int)n0 - 1; injKey(SDLK_M); }});
        T.push_back({2, [&] { check(dlg == DLG_MAT, "Key M opens the Materials Lab"); injClick(614, 222); }});
        T.push_back({2, [&] { check(dMat.name == "Gold Leaf", "Materials Lab: preset tile picks Gold Leaf"); injClick(880, 617); }});
        T.push_back({2, [&] { check(dlg == DLG_NONE && scene.objs[sel].mat.name == "Gold Leaf", "Materials Lab: OK applies the material"); injClick(60, 551 + 18); }});
        T.push_back({2, [&] {
            check(hasSel() && scene.objs[sel].type == OT_TERRAIN, "Object list: clicking a row selects the terrain");
            hm0 = hasSel() ? scene.objs[sel].hm.get() : nullptr;
            injKey(SDLK_T);
        }});
        T.push_back({2, [&] { check(dlg == DLG_TER, "Key T opens the Terrain Editor"); injClick(799, 223); }});
        T.push_back({2, [&] {
            float u = 0.5f, v = 0.5f, before = tWork ? tWork->sample(u, v) : 0;
            (void)before;
            injMove(400, 320); injButton(1, true, 400, 320);
        }});
        T.push_back({2, [&] { injButton(1, false, 400, 320); }});
        T.push_back({2, [&] { injClick(940, 667); }});
        T.push_back({2, [&] {
            check(dlg == DLG_NONE && scene.objs[sel].hm.get() != hm0, "Terrain Editor: Volcano + paint + OK replaces the height map");
            injClick(358, 13);
        }});
        T.push_back({2, [&] { check(palette == 2, "Tab SKY & FOG opens the sky palette"); injClick(345, 55); }});
        T.push_back({2, [&] {
            check(scene.sky.name == "Golden Hour", "Sky palette: preset thumbnail applies Golden Hour");
            haze0 = scene.sky.haze;
            injMove(860, 50); injButton(1, true, 860, 50);
        }});
        T.push_back({1, [&] { injMove(880, 50); }});
        T.push_back({1, [&] { injMove(900, 50); }});
        T.push_back({1, [&] { injButton(1, false, 900, 50); }});
        T.push_back({2, [&] {
            check(scene.sky.haze > haze0, "Thumbwheel: dragging right increases Haze");
            float a0 = scene.sky.sunAz;
            injMove(PX + 10 + 566 + 32, PY + 30); injButton(1, true, PX + 10 + 566 + 32, PY + 30);
            haze0 = a0;
        }});
        T.push_back({1, [&] { injMove(PX + 10 + 566 + 52, PY + 30); }});
        T.push_back({1, [&] { injButton(1, false, PX + 10 + 566 + 52, PY + 30); }});
        T.push_back({2, [&] {
            check(std::fabs(scene.sky.sunAz - haze0) > 1.f, "Sun ball: dragging moves the sun");
            p0 = V3(scene.cam.yaw, 0, 0);
            injMove(81, 171); injButton(1, true, 81, 171);
        }});
        T.push_back({1, [&] { injMove(101, 171); }});
        T.push_back({1, [&] { injButton(1, false, 101, 171); }});
        T.push_back({2, [&] {
            check(std::fabs(scene.cam.yaw - p0.x) > 1.f, "Camera trackball: dragging orbits the camera");
            std::string f = testDir + "/selftest.mir";
            size_t n = scene.objs.size();
            std::string sky = scene.sky.name;
            handleFile(2, f);
            scene.objs.clear();
            handleFile(1, f);
            check(scene.objs.size() == n && scene.sky.name == sky, "Save and reopen a .mir scene");
            injClick(205, 13);
        }});
        T.push_back({2, [&] { n0 = scene.objs.size(); injClick(1190, 49); }});
        T.push_back({3, [&] { check(mainR.running() || mainR.finished(), "Random World builds a landscape and renders"); }});
        T.push_back({1, [&] {
            if (mainR.running()) { testIdx--; return; }
            scene.render.width = 240;  // a square size, different from the viewport
            scene.render.height = 240;
            handleFile(3, testDir + "/selftest.png");
        }});
        T.push_back({1, [&] {
            if (fileActive) { testIdx--; return; }
            unsigned char hdr[24] = {};
            FILE* fp = std::fopen((testDir + "/selftest.png").c_str(), "rb");
            size_t n = fp ? std::fread(hdr, 1, 24, fp) : 0;
            if (fp) std::fclose(fp);
            auto be = [&](int o) { return (hdr[o] << 24) | (hdr[o + 1] << 16) | (hdr[o + 2] << 8) | hdr[o + 3]; };
            check(n == 24 && be(16) == 240 && be(20) == 240, "Save PNG uses the image size (240 x 240 square)");
            // at the Viewport size, the finished viewport render is saved straight away
            scene.render.width = VW;
            scene.render.height = VH;
            std::string f = testDir + "/selftest-viewport.png";
            std::remove(f.c_str());
            handleFile(3, f);
            std::memset(hdr, 0, sizeof hdr);
            fp = std::fopen(f.c_str(), "rb");
            n = fp ? std::fread(hdr, 1, 24, fp) : 0;
            if (fp) std::fclose(fp);
            check(!fileActive && n == 24 && be(16) == VW && be(20) == VH, "Save PNG at Viewport size writes the render instantly");
            scene.render = RenderOpts();
            injKey(SDLK_2);
        }});
        T.push_back({3, [&] { check(scene.cam.view == VIEW_TOP, "Key 2 switches to the top view"); injKey(SDLK_1); }});
        // rotation rings and keys
        static float rx, ry, tdx, tdy, rotY0;
        static size_t undo0;
        static int ringTry;
        auto aimRing = [this](float phi) {
            const Object& o = scene.objs[sel];
            Camera c = cam();
            float x2, y2;
            toScreen(c, ringPoint(1, o.pos, ringRadius(o), phi), rx, ry);
            toScreen(c, ringPoint(1, o.pos, ringRadius(o), phi + 0.05f), x2, y2);
            float l = std::max(1e-3f, std::hypot(x2 - rx, y2 - ry));
            tdx = (x2 - rx) / l * 4.f; tdy = (y2 - ry) / l * 4.f;
            injMove(rx, ry);
        };
        T.push_back({3, [&] {
            sel = -1;
            for (size_t i = 0; i < scene.objs.size(); i++)
                if (canRotate(scene.objs[i])) { sel = (int)i; break; }
            if (hasSel()) { scene.objs[sel].rot = V3(0); scene.objs[sel].update(); }
            editMode = 1;
            ringTry = 0;
        }});
        T.push_back({2, [&, aimRing] { if (hasSel()) aimRing(0.8f); }});
        T.push_back({1, [&, aimRing] {
            // try other points on the ring if this one is crossed by another ring on screen
            if (hasSel() && ringHover != 1 && ++ringTry < 9) { aimRing(0.8f + ringTry * 0.7f); testIdx--; return; }
            check(ringHover == 1, "Rotate mode: hovering the green ring picks the Y axis");
            undo0 = undoS.size();
            injButton(1, true, rx, ry);
        }});
        for (int i = 1; i <= 4; i++) T.push_back({1, [&, i] { injMove(rx + tdx * i, ry + tdy * i); }});
        T.push_back({1, [&] { injButton(1, false, rx + tdx * 4, ry + tdy * 4); }});
        T.push_back({2, [&] {
            const V3 r = hasSel() ? scene.objs[sel].rot : V3(0);
            check(hasSel() && std::fabs(r.y) > 2.f && std::fabs(r.x) < 0.5f && std::fabs(r.z) < 0.5f && undoS.size() == undo0 + 1,
                  "Dragging the green ring turns the object around Y only");
            rotY0 = r.y;
            injKey(SDLK_RIGHTBRACKET);
        }});
        T.push_back({2, [&] {
            float d = std::fmod(scene.objs[sel].rot.y - rotY0 + 540.f, 360.f) - 180.f;
            check(std::fabs(d - 15.f) < 0.01f, "] turns the selection 15 deg");
            editMode = 0;
        }});
        // imported picture textures (BMP works with or without SDL3_image)
        static std::string texPath;
        T.push_back({2, [&] {
            std::string dir = testDir + "/tex dir_1";  // a space and an underscore, to test path saving
            SDL_CreateDirectory(dir.c_str());
            texPath = dir + "/red_blue.bmp";
            SDL_Surface* sf = SDL_CreateSurface(64, 32, SDL_PIXELFORMAT_ARGB8888);
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 64; x++)
                    ((uint32_t*)((uint8_t*)sf->pixels + y * sf->pitch))[x] = x < 32 ? 0xFFFF0000u : 0xFF0000FFu;
            SDL_SaveBMP(sf, texPath.c_str());
            SDL_DestroySurface(sf);
            scene.objs.push_back(makeObject(OT_SPHERE, 4242));
            sel = (int)scene.objs.size() - 1;
            openMaterialLab();
            handleFile(5, texPath);
        }});
        T.push_back({2, [&] {
            check(dlg == DLG_MAT && dMat.tex == TX_IMAGE && dMat.image && dMat.image->w == 64 && dMat.image->h == 32,
                  "Materials Lab: Import Image loads a picture");
            closeDialog(true);
        }});
        T.push_back({2, [&] {
            const Material& m = scene.objs[sel].mat;
            auto px = renderNow(materialScene(m), 48, 48, false);
            int red = 0, blue = 0;
            for (uint32_t c : px) {
                int r = (c >> 16) & 255, g2 = (c >> 8) & 255, b = c & 255;
                if (r > 60 && r > 2 * b && r > 2 * g2) red++;
                if (b > 60 && b > 2 * r && b > 2 * g2) blue++;
            }
            check(m.tex == TX_IMAGE && red > 30 && blue > 30, "The picture shows on the rendered object");
            std::string f = testDir + "/textured.mir";
            saveScene(scene, f);
            Scene s2;
            std::string err;
            std::vector<std::string> missing;
            bool ok = loadScene(s2, f, err);
            if (ok) resolveTextures(s2, testDir, missing);
            const Material* m2 = ok && !s2.objs.empty() ? &s2.objs.back().mat : nullptr;
            check(m2 && m2->tex == TX_IMAGE && m2->imagePath == texPath && m2->image && missing.empty(),
                  "Saved scenes keep the picture (path with space and underscore)");
            scene.objs.pop_back();
            sel = -1;
            dirty();
        }});
        T.push_back({3, [&] { injClick(SW - 6 - 5 * 66 - 72 + 30, 13); }});
        T.push_back({3, [&] {
            check(keysMenu, "Keys button opens the shortcut menu");
            float cx = 0, cy = 0;
            if (keyItemPos("Side view", cx, cy)) injClick(cx, cy);
        }});
        T.push_back({3, [&] {
            check(!keysMenu && scene.cam.view == VIEW_SIDE, "Clicking a menu row runs its shortcut");
            injKey(SDLK_K);
        }});
        T.push_back({3, [&] {
            check(keysMenu, "K opens the shortcut menu");
            injClick(700, 700);
        }});
        T.push_back({3, [&] { check(!keysMenu && scene.cam.view == VIEW_SIDE, "Clicking outside closes the menu without side effects"); injKey(SDLK_1); }});
        T.push_back({3, [&] { injKey(SDLK_O); }});
        T.push_back({3, [&] {
            check(dlg == DLG_RENDER, "O opens Render Options");
            injClick(330 + 20 + 70, 130 + 58 + 40 + 9);  // "4K UHD" preset
        }});
        T.push_back({3, [&] {
            check(scene.render.width == 3840 && scene.render.height == 2160, "4K preset sets 3840 x 2160");
            injKey(SDLK_ESCAPE);
        }});
        T.push_back({3, [&] {
            check(dlg == DLG_NONE && scene.render.width == 1920 && scene.render.height == 1080,
                  "Cancel restores the previous image size");
            scene.render.width = 320;
            scene.render.height = 180;
            scene.render.aa = 2;
            handleFile(4, testDir + "/file-render.png");
        }});
        T.push_back({1, [&] {
            if (fileActive) { testIdx--; return; }
            unsigned char hdr[24] = {};
            FILE* fp = std::fopen((testDir + "/file-render.png").c_str(), "rb");
            size_t n = fp ? std::fread(hdr, 1, 24, fp) : 0;
            if (fp) std::fclose(fp);
            auto be = [&](int o) { return (hdr[o] << 24) | (hdr[o + 1] << 16) | (hdr[o + 2] << 8) | hdr[o + 3]; };
            check(n == 24 && be(16) == 320 && be(20) == 180, "Render to File writes a 320 x 180 PNG");
            scene.render = RenderOpts();
        }});
        T.push_back({3, [&] {
            std::printf("Self-test: %d passed, %d failed\n", testPass, testFails);
            running = false;
        }});
    }
    void stepSelfTest() {
        if (testIdx >= test.size()) return;
        if (testWait > 0) { testWait--; return; }
        size_t i = testIdx++;
        test[i].act();
        if (testIdx < test.size()) testWait = test[testIdx].wait;
    }

    void run() {
        while (running) {
            stepSelfTest();
            pollEvents();
            processFiles();
            updateRenders();
            drawFrame();
            present();
        }
        mainR.cancel(); nanoR.cancel(); matR.cancel(); terR.cancel();
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
    }
};

// ------------------------------------------------------------------ entry point
static void usage() {
    std::printf(
        "Mirador 3D - a fractal landscape studio\n\n"
        "Usage:\n"
        "  mirador                         start the studio\n"
        "  mirador SCENE.mir               start and open a scene\n"
        "  mirador --render SCENE.mir|demo OUT.png [W H]   render without a window\n"
        "                                  (size defaults to the scene's Render Options)\n"
        "  mirador --icon OUT.png [SIZE]   render the application icon\n"
        "  mirador --version\n"
        "  mirador --help\n");
}

int main(int argc, char** argv) {
    std::string open, shot, selftestDir;
    int shotPalette = -1, shotDialog = 0, shotW = 0, shotH = 0;
    bool shotRender = false, shotHelp = false, shotKeys = false, shotRotate = false;
    std::string shotImage;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") { usage(); return 0; }
        if (a == "--version" || a == "-v") {
            std::printf("Mirador 3D %s\nCopyright (C) 2026 librelifecode\n"
                        "License GPLv3+: GNU GPL version 3 or later <https://gnu.org/licenses/gpl.html>\n"
                        "This is free software: you are free to change and redistribute it.\n"
                        "There is NO WARRANTY, to the extent permitted by law.\n", MIRADOR_VERSION);
            return 0;
        }
        if (a == "--render" && i + 2 < argc) {
            std::string in = argv[i + 1], out = argv[i + 2];
            Scene s;
            std::string err;
            if (in == "demo") s = defaultScene();
            else if (!loadScene(s, in, err)) { std::fprintf(stderr, "Cannot load %s: %s\n", in.c_str(), err.c_str()); return 1; }
            {
                std::vector<std::string> missing;
                size_t k = in.find_last_of('/');
                resolveTextures(s, k == std::string::npos ? "." : in.substr(0, k), missing);
                for (auto& m : missing) std::fprintf(stderr, "Warning: picture not found: %s\n", m.c_str());
            }
            // size: command line, else the scene's Render Options
            if (i + 4 < argc) { s.render.width = std::atoi(argv[i + 3]); s.render.height = std::atoi(argv[i + 4]); }
            s.render.clampAll();
            int W = s.render.width, H = s.render.height;
            std::printf("Rendering %dx%d...\n", W, H);
            auto px = renderNow(s, W, H, true, frameScaleFor(W, H, VW, VH));
            if (!writePNG(out, px.data(), W, H)) { std::fprintf(stderr, "Cannot write %s\n", out.c_str()); return 1; }
            std::printf("Wrote %s\n", out.c_str());
            return 0;
        }
        if (a == "--icon" && i + 1 < argc) {
            int sz = i + 2 < argc ? std::atoi(argv[i + 2]) : 256;
            Img im = App::makeIconImage(sz);
            return writePNG(argv[i + 1], im.px.data(), sz, sz) ? 0 : 1;
        }
        if (a == "--screenshot" && i + 1 < argc) { shot = argv[++i]; continue; }
        if (a == "--palette" && i + 1 < argc) { shotPalette = std::atoi(argv[++i]); continue; }
        if (a == "--dialog" && i + 1 < argc) {
            std::string d = argv[++i];
            shotDialog = d == "mat" ? 1 : d == "ter" ? 2 : d == "attr" ? 3 : d == "render" ? 4 : 0;
            continue;
        }
        if (a == "--shot-render") { shotRender = true; continue; }
        if (a == "--shot-help") { shotHelp = true; continue; }
        if (a == "--shot-keys") { shotKeys = true; continue; }
        if (a == "--shot-rotate") { shotRotate = true; continue; }
        if (a == "--shot-image" && i + 1 < argc) { shotImage = argv[++i]; continue; }
        if (a == "--shot-size" && i + 2 < argc) { shotW = std::atoi(argv[i + 1]); shotH = std::atoi(argv[i + 2]); i += 2; continue; }
        if (a == "--selftest" && i + 1 < argc) { selftestDir = argv[++i]; continue; }
        if (a[0] != '-') open = a;
    }
    App* app = new App();
    if (!app->init()) return 1;
    if (!open.empty()) app->handleFile(1, open);
    if (!shot.empty()) {
        app->shotPath = shot;
        app->shotFrames = 20;
        if (shotPalette >= 0) app->palette = shotPalette;
        if (!shotImage.empty()) {  // put a picture on the sphere and the pyramid
            std::string err;
            auto img = loadTexImage(shotImage, err);
            if (!img) std::fprintf(stderr, "Cannot load %s: %s\n", shotImage.c_str(), err.c_str());
            for (auto& o : app->scene.objs)
                if (img && (o.type == OT_SPHERE || o.type == OT_PYRAMID)) {
                    o.mat.tex = TX_IMAGE;
                    o.mat.image = img;
                    o.mat.imagePath = shotImage;
                    Material plain;
                    plain.tex = TX_IMAGE; plain.image = img; plain.imagePath = shotImage; plain.name = "Image";
                    o.mat = plain;
                }
        }
        if (shotRender) { app->startRender(); app->shotWaitRender = true; }
        app->showHelp = shotHelp;
        app->keysMenu = shotKeys;
        if (shotRotate) {
            for (size_t i = 0; i < app->scene.objs.size(); i++)
                if (app->scene.objs[i].type == OT_PYRAMID) { app->sel = (int)i; break; }
            app->editMode = 1;
            app->palette = 1;
        }
        if (shotW > 0 && shotH > 0) { app->scene.render.width = shotW; app->scene.render.height = shotH; app->scene.render.clampAll(); }
        if (shotDialog == 4) app->openRenderOptions();
        else if (shotDialog) {
            int want = shotDialog == 2 ? OT_TERRAIN : OT_SPHERE;
            for (size_t i = 0; i < app->scene.objs.size(); i++)
                if (app->scene.objs[i].type == want) { app->sel = (int)i; break; }
            if (shotDialog == 1) app->openMaterialLab();
            else if (shotDialog == 2) app->openTerrainEditor();
            else app->openAttributes();
        }
    }
    if (!selftestDir.empty()) {
        app->testDir = selftestDir;
        app->buildSelfTest();
        app->testWait = 10;
    }
    app->run();
    int fails = app->testFails;
    delete app;
    return fails ? 2 : 0;
}
