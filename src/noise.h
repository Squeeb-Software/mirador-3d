// Mirador 3D - a fractal landscape studio and raytracer
// Copyright (C) 2026 librelifecode
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version. It is distributed WITHOUT ANY WARRANTY; see the
// LICENSE file or <https://www.gnu.org/licenses/> for details.

// Mirador 3D - procedural noise
#pragma once
#include "vmath.h"

float perlin(float x, float y, float z);              // ~[-1,1]
inline float perlin(const V3& p) { return perlin(p.x, p.y, p.z); }
float fbm(const V3& p, int octaves, float lac = 2.0f, float gain = 0.5f);   // ~[-1,1]
float turbulence(const V3& p, int octaves);           // [0,1]
float ridged(const V3& p, int octaves);               // [0,1]
