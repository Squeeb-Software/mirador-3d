# Mirador 3D

A fractal landscape studio and raytracer for Debian GNU/Linux, written in C++17 and
compiled to a native binary. It recreates the feel of the classic late-90s landscape
programs: a stone-and-brushed-metal interface, raytraced shape icons, a chrome camera
trackball, sky presets, a Materials Lab, a Terrain Editor and a progressive renderer that
resolves the image from fat pixels down to anti-aliased detail.

![Mirador 3D](docs/screenshot.png)

## Install (Debian 13 "trixie" or newer, amd64 and arm64)

Add the APT repository once, and updates arrive with `sudo apt upgrade`:

```bash
sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL https://squeeb-software.github.io/mirador-3d/mirador-3d.gpg | sudo tee /etc/apt/keyrings/mirador-3d.gpg > /dev/null
sudo curl -fsSLo /etc/apt/sources.list.d/mirador-3d.sources https://squeeb-software.github.io/mirador-3d/mirador-3d.sources
sudo apt update
sudo apt install mirador-3d
```

Or download the `.deb` for your machine from the
[latest release](https://github.com/Squeeb-Software/mirador-3d/releases/latest) and install it
with `sudo apt install ./mirador-3d_*.deb`.

The package installs `/usr/bin/mirador`, a desktop menu entry and icon, a manual page
(`man mirador`) and a file type so `.mir` scenes open in Mirador 3D. Its library
dependencies beyond the C++ runtime are `libsdl3-0` and `libsdl3-image0`.

## Build from source

```bash
sudo apt install build-essential pkg-config libsdl3-dev libsdl3-image-dev
make -j"$(nproc)"
./mirador
```

`make deb` builds `build/mirador-3d_<version>_<arch>.deb`; `sudo make install` installs
to `/usr/local` instead.

## Releases

Every push is built and tested for amd64 and arm64 by
[GitHub Actions](.github/workflows/debian.yml). To release, set `VERSION` in the
`Makefile`, add an entry to `packaging/changelog`, commit, and push a matching tag
(`1.2.0` → `v1.2.0`, `1.2.0~beta1` → `v1.2.0-beta1`). The workflow attaches the packages
to a GitHub release and, for non-prerelease versions, republishes the signed APT
repository on GitHub Pages with [`packaging/apt-repo.sh`](packaging/apt-repo.sh). The
signing key is the `APT_SIGNING_KEY` repository secret; its public half is
[`packaging/mirador-3d-archive-keyring.asc`](packaging/mirador-3d-archive-keyring.asc).

## Using it

The screen is laid out like the classic tools:

* **Top palettes**: switch between **Create**, **Edit** and **Sky & Fog**.
  * **Create**: water, cloud and ground planes; terrain; stone; sphere, cube, cylinder,
    cone, pyramid, torus, disc; radial light. Also *Random World* and *Demo Scene*.
  * **Edit**: Materials Lab tile, Move / Rotate / Resize modes, Attributes, Terrain Editor,
    Land (drop onto the surface below), Duplicate, Delete, Randomize, Undo/Redo, and
    **X- X+ Y- Y+ Z- Z+** buttons that turn the selection 15° around each axis.
  * **Sky & Fog**: eight sky presets, color swatches, the sun ball, and thumbwheels for
    haze, fog, fog height, ambient, cloud cover, cloud height, sun power and stars.
    Night skies get a moon opposite the sun.
* **Left column**: nano preview (live mini render), camera trackball, pan/lift/zoom pads,
  Camera/Top/Front/Side views, field of view, the **Render** sphere, AA, Wire and Ghost
  toggles, progress, **Render Options...**, and an object list.
* **Viewport**: wireframes with depth cueing and ground shadows. The selected object gets
  red bracket handles and **A M E L** buttons (Attributes, Materials, terrain Edit, Land).
  After you edit, the old render disappears and the wireframe shows until you render again.
  Turn on **Ghost** (left column, or `G`) to keep the old render dimmed behind the wireframe instead.
* **Bottom bar**: describes whatever control is under the mouse.
* **Keys** (title bar, or `K`): a drop-down listing every keyboard shortcut. Click a row to run it.

### Mouse and keys

| Action | Control |
| --- | --- |
| Select / double-click for materials | Left click |
| Move · rotate · resize (by mode) | Left drag (Shift: vertical / roll / height only) |
| Orbit · pan · zoom | Right drag · middle drag · wheel |
| Render / stop | `R` or `F5` / `Esc` |
| Move / Rotate / Resize mode | `Q` `W` `E` |
| Turn left / right 15° (Shift: 1°) | `[` `]` |
| Materials Lab · Terrain Editor · Attributes · Land | `M` `T` `A` `L` |
| Views | `1` camera, `2` top, `3` front, `4` side, `Home` reset |
| Undo · redo · duplicate · delete | `Ctrl+Z` · `Ctrl+Y` · `Ctrl+D` · `Del` |
| New · open · save · save PNG | `Ctrl+N` · `Ctrl+O` · `Ctrl+S` · `Ctrl+E` |
| Wireframe over render · ghost old render | `Space` · `G` |
| Render options · render to file | `O` · `Ctrl+R` |
| Help overlay · shortcut menu | `F1` · `K` |

Thumbwheels: drag sideways or use the mouse wheel; hold Shift for fine control.

![Keyboard shortcut menu](docs/keys-menu.png)
![Materials Lab](docs/materials-lab.png)
![Terrain Editor](docs/terrain-editor.png)

### Render options

Click **Render Options...** in the left column, or press `O`. The settings are saved with
the scene.

* **Image size**: presets from 720p to 4K, square, portrait and phone, or type any width and
  height up to 7680 pixels (about 33 megapixels at most). **Swap** flips landscape and
  portrait. When the image is a different shape from the viewport, **Frame** shows what the
  picture will include: everything outside the gold outline is dimmed.
* **Anti-aliasing**: Off, Normal, Fine or Super. At 1920 x 1080 on a 16-core machine, the demo
  scene takes about 0.6 s, 1.2 s, 2.5 s and 9 s.
* **Reflection depth**: how many times rays bounce between mirrors, water and glass (1-12).
* **Exposure** and **Shadows**.
* **Saving**: **Save PNG** (left column), **Export** (title bar), `Ctrl+E`, and
  **Render to File...** (`Ctrl+R`) all save at this image size. After you pick a file name,
  the framed view is rendered at full size in the background and written as a PNG. You can
  keep working; Stop or `Esc` cancels it. With the **Viewport** size and a finished render,
  the PNG is saved instantly.

The quality settings also apply to the viewport render.

![Render Options](docs/render-options.png)

### Terrain Editor

Generators (Fractal, Mountains, Ridges, Canyon, Volcano, Dunes) produce a new variation on
every click. Filters: hydraulic Erode, Crater, Terraces, Smooth, Sharpen, Raise/Lower,
Invert, Edge Fade, Add Noise and Normalize. Paint on the height map with the left button to
raise land and the right button to lower it. You can set the grid to 64–512 and change the
terrain's height. A raytraced preview updates as you work; drag it to spin it.

### Rotating objects

Select an object and press `W` (or click **Rotate** on the Edit palette). Three rings appear
around it: **red** turns it around the X axis, **green** around the vertical Y axis and **blue**
around the Z axis. Drag a ring to turn the object around just that axis; hold `Ctrl` to snap
to 15° steps. The angle is shown next to the mouse while you drag. Dragging the object itself
still spins it freely.

For exact steps, use the **X- X+ Y- Y+ Z- Z+** buttons on the Edit palette (15° each), the `[`
and `]` keys (turn left/right; hold Shift for 1°), or type angles in **Attributes** (`A`).

![Rotation rings](docs/rotate-rings.png)

### Materials

There are 16 presets (Chrome, Gold Leaf, Glass, Ocean Water, Alpine Terrain, Red Canyon,
Granite, White Marble, Mossy Rock, Lava Flow, Glacier Ice, Oak Wood, Checkerboard,
Alien Glow, Terracotta, Meadow Ground). Each uses one of 10 procedural textures (solid,
strata, marble, granite, altitude snow-line, wood, checker, mottled, lava, waves) and has
diffuse, ambient, specular, shininess, metallic, reflection, transparency, refraction,
bump and glow settings.

**Imported pictures**: in the Materials Lab, click **Import Image...** and pick a PNG, JPG,
WebP, BMP, TGA, GIF or TIFF file. Choose how it wraps onto the object: **Auto** (from the
object's shape), **Box** (from six sides), **Top** (straight down, good for terrain), **Ball**
(like a globe) or **Tube** (around the sides). **Texture Scale** sets how many times the
picture repeats; on water and ground planes it repeats every 20 units. Pictures larger than
4096 pixels are scaled down. Scenes save the picture's file path, so keep the picture with the
scene: if it has moved, Mirador also looks for it in the scene's folder.

![Imported picture](docs/imported-texture.png)

## Command line

```bash
mirador examples/demo.mir                         # open a scene
mirador --render examples/demo.mir out.png 1920 1080   # render without a window
mirador --render demo out.png                     # size and quality from the scene's Render Options
mirador --icon icon.png 256                       # render the app icon
mirador --version
```

Scenes are saved as `.mir` text files.

## How it works

* `src/raytrace.cpp`: a multithreaded raytracer using all CPU cores. Terrains use a
  height-field grid walk with per-cell and per-block height limits for speed; stones and
  tori use sphere tracing. It also handles reflections, refraction, Fresnel water, hard
  shadows, cloud shadows, height fog and haze. Images render progressively in 16→1 pixel
  blocks, then an adaptive anti-aliasing pass.
* `src/scene.cpp`: objects, the material and sky presets, terrain generators including
  droplet-based hydraulic erosion, and the scene file format.
* `src/gfx.cpp`, `src/app.cpp`: the interface, drawn in software into one framebuffer and
  shown with SDL3. Includes the immediate-mode widgets, wireframes and dialogs.

### Self-test

`./mirador --selftest /tmp` opens the window and drives it with synthetic mouse and
keyboard events: creating, dragging, rendering, the dialogs, sky controls, save/load and
PNG export. It prints PASS/FAIL for each check.

## License

Copyright (C) 2026 librelifecode

Mirador 3D is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of
the License, or (at your option) any later version. It is distributed in the hope that it will
be useful, but WITHOUT ANY WARRANTY. See [LICENSE](LICENSE) for the full text.

*Mirador 3D is an original program inspired by the classic landscape tools of the 1990s.
It shares no code or artwork with them.*
