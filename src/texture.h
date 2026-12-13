// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - loading imported texture pictures
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "scene.h"

// Loads a picture (PNG, JPG, WebP, BMP, TGA, GIF... with SDL3_image; BMP only without it).
// Results are cached by path. Returns nullptr and sets err on failure.
std::shared_ptr<const TexImage> loadTexImage(const std::string& path, std::string& err);
// File-name patterns the loader understands, for file dialogs ("png;jpg;...")
const char* texImagePatterns();
// Loads every picture a scene refers to. Paths that do not exist are also tried next to the
// scene file (baseDir). Names of pictures that could not be found are added to missing.
void resolveTextures(Scene& s, const std::string& baseDir, std::vector<std::string>& missing);
