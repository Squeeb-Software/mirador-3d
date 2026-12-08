// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - minimal PNG writer (uncompressed deflate)
#pragma once
#include <cstdint>
#include <string>

// pixels: ARGB 0xAARRGGBB, row-major
bool writePNG(const std::string& path, const uint32_t* px, int w, int h);
