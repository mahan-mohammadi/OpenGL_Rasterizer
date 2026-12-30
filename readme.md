# OpenGL Real-Time Renderer

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C) ![OpenGL](https://img.shields.io/badge/OpenGL-3.3_Core-5586A4) ![Linux](https://img.shields.io/badge/platform-Linux-333333) ![Tests](https://img.shields.io/badge/tests-22%2F22_passing-248a65) ![Editor](https://img.shields.io/badge/editor-Dear_ImGui-7664ac)

A Linux-first C++20 real-time graphics engine, procedural world showcase, and playable first-person survival sandbox built around an explicit OpenGL 3.3 Core forward HDR pipeline.

![Procedural World — native renderer output](showcase/screenshots/world_hero.png)

*Procedural World Showcase · Eroded ridged terrain, geometry clipmaps, ocean wave spectrum, interior-mapped city, instanced foliage, volumetric clouds & Rayleigh sky*

[Showcase](#showcase) · [Features](#features) · [Build](#build) · [Quick start](#quick-start) · [Scene editor](#scene-editor) · [Documentation](#documentation) · [Architecture](#rendering-architecture)

## Showcase

All images below are actual native renderer output (no AI-generated imagery, upscaling, or external rendering software). Lab captures were rendered on Mesa Intel HD Graphics P530; 16:9 widescreen Procedural World captures were rendered headless at 1280×720 via Xvfb / Mesa.

### Procedural World Showcase

| Island Panorama | Interior-Mapped City |
| :---: | :---: |
| ![World Hero](showcase/screenshots/world_hero.png) | ![Interior-Mapped City](showcase/screenshots/world_city_interior.png) |
| Ridged fractal terrain, hydraulic erosion, clipmaps, ocean & foliage | Ray–box 3D interior mapping, Venetian blinds, Fresnel glass & bloom |

| Ocean Wave Spectrum | Hydraulic Erosion & Foliage |
| :---: | :---: |
| ![Ocean Wave Spectrum](showcase/screenshots/world_ocean_sunset.png) | ![Terrain Erosion](showcase/screenshots/world_terrain_erosion.png) |
| 8-wave Gerstner spectrum, Beer–Lambert depth, foam & volumetric clouds | Eroded mountain gullies, texture splatting, instanced trees & SSS grass |

### Material, Reflection & Lighting Labs

| Hybrid Reflection Lab | Optics Lab |
| :---: | :---: |
| ![Planar reflections and local probes](showcase/screenshots/m108_reflection_1080p.png) | ![Optical material samples](showcase/screenshots/m108_optics_1080p.png) |
| Planar floor reflections and cached HDR probes | Transmission, absorption, rough refraction and dispersion |

| Advanced Material Lab | Ancient Temple |
| :---: | :---: |
| ![Advanced material pairs](showcase/screenshots/m108_materials_1080p.png) | ![Ancient Temple](showcase/screenshots/m108_temple_1080p.png) |
| Clearcoat, anisotropy, sheen and iridescence | Directional lighting and contact-hardening shadows |

| Crystal Cavern | Neon Corridor |
| :---: | :---: |
| ![Crystal Cavern](showcase/screenshots/m108_cavern_1080p.png) | ![Neon Corridor](showcase/screenshots/m108_neon_1080p.png) |
| Emissive geometry and multiscale bloom | Colored lighting and cinematic post-processing |

## Features

| System | Implementation |
| --- | --- |
| **Procedural Terrain** | Ridged fractal elevation, domain warp, 55,000-droplet hydraulic erosion, 4-level geometry clipmaps, triplanar stratified rock PBR (zero cliff stretching), dual-scale anti-tiling, wet shoreline, and anchored rock outcrops |
| **Water & Atmosphere** | 8-wave directional ocean spectrum (Beer–Lambert depth absorption, chromatic seabed caustics, Fresnel reflections, lacy shoreline foam), Rayleigh/Mie scattering with clear foreground aerial perspective, raymarched volumetric clouds |
| **City & Urban Hardscape** | Multi-part architectural towers (podiums, setback wings, slab edges, pilasters, parapets, HVAC penthouses) with low-E glazing, per-pane normal warp, rainwater grime, cascade shadows, asphalt roads, tiled sidewalks, plaza furniture, streetlights, and harbor seawall |
| **Foliage & Instancing** | Density-clustered multi-branching conifers with alpha-tested needle-spray cards, rough bark trunks, interior crown AO, backlit SSS, patchy dry grass, plus a 10,000-object frustum-culled benchmark scene |
| **Physically Based Shading** | Cook–Torrance GGX, metallic/roughness, normal/roughness/AO/emissive maps, clearcoat, anisotropy, Charlie sheen, iridescence, split-sum IBL |
| **Optical Materials** | Screen-space transmission, Fresnel, Beer–Lambert absorption, rough refraction, RGB dispersion |
| **Hybrid Reflections** | Mirrored-camera planar captures, cached box-projected cubemap probes, legacy SSR, half-resolution Hi-Z SSR, temporal stabilization |
| **Shadows & Occlusion** | 3-cascade directional CSM, PCF, PCSS, cached point-light cubemap shadows, scalable SSAO |
| **Post-Processing** | Gaussian or multiscale HDR bloom, crepuscular god rays, anamorphic lens flare, motion bloom, AgX / ACES tone mapping, color grading presets, vignette, FXAA |
| **Gameplay & Tests** | First-person survival controller (`PlayerController`, `CollisionWorld`, `Terrain`), `test_gameplay` (14/14) and `test_renderer` (8/8) |
| **Editor & Assets** | Optional Dear ImGui editor, Assimp OBJ/glTF/GLB import, Radiance HDR & OpenEXR environments, `#include` shader hot-reload |

See [docs/FEATURES.md](docs/FEATURES.md) for the complete system-by-system breakdown and [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the frame graph and shader module layout.

## Build

Requires a C++20 compiler, CMake 3.20+, Ninja, OpenGL 3.3 Core, GLFW, Assimp, GLM and stb. GLAD is bundled. Python 3 is used by the scene and capture tools.

**Arch Linux**

```bash
sudo pacman -Syu cmake ninja glfw assimp glm stb python
# Optional editor and EXR dependencies:
sudo pacman -Syu nlohmann-json openexr
```

**Ubuntu / Debian**

```bash
sudo apt install build-essential cmake ninja-build libglfw3-dev \
    libassimp-dev libglm-dev libstb-dev python3
# Optional editor and EXR dependencies:
sudo apt install nlohmann-json3-dev libopenexr-dev
```

```bash
git clone https://github.com/mahan-mohammadi/OpenGL_Rasterizer.git
cd OpenGL_Rasterizer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/test_renderer
```

OpenEXR 3 support is optional; configure with `-DRENDERER_ENABLE_OPENEXR=OFF` to build without it. On rolling-release distributions keep OpenEXR and its dependencies ABI-compatible.

### Editor build

```bash
cmake -S . -B build-ui -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DRENDERER_ENABLE_UI=ON
cmake --build build-ui -j$(nproc)
```

CMake can fetch Dear ImGui v1.91.9, or use an existing checkout via `-DIMGUI_DIR=/path/to/imgui`. Optional transform gizmos require a compatible [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) checkout supplied through `-DIMGUIZMO_DIR=/path/to/ImGuizmo`. Docking requires a docking-enabled ImGui checkout.

## Quick start

```bash
# Procedural World Showcase (eroded ridged terrain, clipmaps, ocean wave spectrum,
# interior-mapped city, instanced foliage, volumetric clouds, Rayleigh sky, smoke & particles)
./build/renderer --scene world --atmosphere --clouds --god-rays \
    --anamorphic --agx --color-grade golden --bloom-pyramid --fxaa

# Visualize geometry clipmap LOD rings
./build/renderer --scene world --clipmap-lod --atmosphere --clouds --fxaa

# Playable first-person survival world
./build/renderer --scene survival --atmosphere --clouds --ssao --fxaa

# Hybrid reflections without screen-space artifacts on the marked floor
./build/renderer --scene reflection --planar --probes \
    --probe-size 256 --quality medium --fxaa --stats

# Advanced materials
./build/renderer --scene materials --ssao --quality high --fxaa

# Glass and dispersion
./build/renderer --scene optics --bloom-pyramid --fxaa

# Architectural shadows
./build/renderer --scene temple --pcss --shadow-light-angle 2 \
    --bloom-pyramid --fxaa

# Dedicated temporal SSR (optional)
./build/renderer --scene reflection --planar --probes \
    --ssr-temporal --ssr-steps 16 --quality medium --fxaa
```

Built-in scenes: `world`, `survival`, `demo`, `realistic`, `stylized`, `gallery`, `neon`, `cavern`, `temple`, `optics`, `reflection`, `materials`, `stress`. No external model downloads are required for these scenes.

New atmosphere & cinematic post-FX flags: `--atmosphere`, `--clouds`, `--god-rays`, `--anamorphic`, `--motion-bloom`, `--agx`, `--color-grade <neutral|teal-orange|moody|golden>`, `--clipmap-lod`, `--sun-dir <x y z>`.

## Documentation

- [docs/FEATURES.md](docs/FEATURES.md) — Complete matrix of rendering, procedural, simulation, and gameplay features.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Frame graph, directory layout, shader `#include` system, and headless testing.

### External models and HDRI

```bash
python3 tools/scene.py fetch Sponza CarConcept AntiqueCamera ToyCar
python3 tools/scene.py run scenes/sponza.json
python3 tools/scene.py run scenes/carconcept.json --renderer build-ui/renderer --ui
```

Direct imports are also supported: `./build/renderer /path/to/model.glb`. Scene launch JSON files contain asset paths, lighting, camera and render settings. External assets retain their original licenses. Full glTF extension-texture support is not yet implemented.

Download an environment from [Poly Haven](https://polyhaven.com/hdris) and use `--env /path/to/environment.hdr` (or `.exr` when OpenEXR support is enabled).

## Scene editor

```bash
./build-ui/renderer --scene materials --ui --quality medium \
    --fxaa --profile-gpu --stats
```

The editor exposes a mesh list, approximate viewport picking, numerical transform editing, PBR material inspection, light controls, HDRI selection, rendering toggles and GPU pass timings. Object edits can be committed, undone or redone. JSON edit overlays can be restored against the same original scene.

| Input | Action |
| --- | --- |
| F10 | Toggle editor / fly-camera mode |
| W / A / S / D, Q / E | Camera movement |
| Shift | Faster movement |
| Mouse / scroll | Look / field of view |
| R | Reset camera |
| F12 | Save renderer screenshot |
| Esc | Exit |

## Rendering architecture

```mermaid
flowchart TD
    A[Scene update and CPU visibility] --> B[Shadows and optional SSAO]
    B --> C[Cached probes and optional planar capture]
    C --> D[Forward opaque HDR shading]
    D --> E{SSR mode}
    E -->|Legacy| F[Opaque reflection re-shading]
    E -->|Hi-Z or temporal| G[Depth pyramid and half-resolution trace]
    G --> H[Optional temporal resolve and bilateral reconstruction]
    H --> I[Specular-only composition]
    E -->|Off| J[Transmission snapshot if needed]
    F --> J
    I --> J
    J --> K[Sorted transparency]
    K --> L[Bloom and ACES tone mapping]
    L --> M[FXAA and display]
    M --> N[Optional ImGui overlay]
```

Planar reflections avoid depth-buffer intersection errors on designated flat surfaces. Local probes supply cached off-screen radiance for curved surfaces. SSR can supply additional visible geometry details, with local or global environment lighting as fallback. The temporal path is conservative stabilization rather than a full stochastic denoiser.

## Benchmarks

Historical measurements on a **ThinkPad P50, Mesa Intel HD Graphics P530 (SKL GT2)**. Actual framebuffer: **1153 × 1254**. These are not 1080p performance claims and are from earlier M10 revisions; modes and workloads differ.

| Reflection Lab configuration | FPS | GPU time |
| --- | ---: | ---: |
| M10.2 · SSR disabled | 86.25 | 12.11 ms |
| M10.2 · Legacy SSR, 16 steps | 42.85 | 23.04 ms |
| M10.2 · Legacy SSR, 32 steps | 36.05 | 27.36 ms |
| M10.2 · Legacy SSR, 64 steps | 28.14 | 36.63 ms |
| M10.2.4 · Planar + 128² probe | 54.17 | 18.26 ms |
| M10.2.4 · Planar + 256² probe | 53.63 | 19.57 ms |

Cached probes reported zero capture faces and zero probe draws in steady-state telemetry. No controlled M10.8 1080p hardware benchmark is reported here.

```bash
./build/renderer --scene reflection --fixed-camera \
    --width 1920 --height 1080 --planar --probes \
    --quality medium --fxaa --profile-gpu --frames 300 --stats
```

Record the actual framebuffer, GPU, driver and quality settings for comparisons. `--profile-gpu` exposes per-pass GPU timings.

## Reproduce the gallery

On a Wayland desktop, force the capture process to use X11 under Xvfb. Install `xorg-server-xvfb` and `xorg-xauth` on Arch if needed.

```bash
env -u WAYLAND_DISPLAY XDG_SESSION_TYPE=x11 \
    xvfb-run -a -s "-screen 0 1920x1080x24" \
    python3 tools/capture_readme.py --renderer build-ui/renderer
```

The script renders six scenes, verifies their exact PNG dimensions and saves them under `showcase/screenshots/`. It does not resize images. Xvfb may use software rendering; do not mix those timings with hardware benchmarks.

## Project layout

```text
assets/shaders/   GLSL rendering passes & shared include modules
docs/             Feature matrix and rendering architecture docs
external/         Third-party dependencies
scenes/           JSON launch configurations
showcase/         Native screenshots and demos
src/game/         First-person survival controller, terrain & collision
src/renderer/     Rendering, geometry, asset and resource systems
src/ui/           Editor and scene authoring
src/world/        Procedural world, erosion, clipmaps, city, ocean & particles
tests/            Shader smoke tests and launcher tests
tools/            Asset fetching, scene launching and capture tooling
```

## Roadmap

M10.1–M10.8 introduces optical materials, hybrid reflections, advanced PBR, quality presets, OpenEXR, GPU profiling, external scenes and interactive editing.

**Milestone 11 — cinematic environments & procedural worlds (implemented)**

- Analytic Rayleigh/Mie atmospheric scattering and aerial perspective
- Raymarched volumetric clouds with self-shadowing and horizon blending
- Crepuscular god rays, anamorphic lens flare, motion bloom, AgX tone mapping & color grading
- Ridged fractal terrain, 55,000-droplet hydraulic erosion & 4-level geometry clipmaps
- 8-wave Gerstner ocean spectrum, procedural city with interior mapping, instanced foliage & volumetric smoke particles

**Next: Milestone 12**

- Depth of field and cinematic camera splines
- Full screen-space contact shadow raymarching & steep parallax occlusion mapping in `scene.frag`
- Expanded glTF material extension import and standalone scene serialization

Current limitations include approximate single-interface transmission, screen-space reflection visibility limits, scene-defined planar reflectors, limited probe coverage, partial glTF material-extension import and edit-overlay persistence rather than fully standalone scene serialization. Object picking is bounds-based; undo/redo is limited to committed object edits.

## Credits and third-party assets

Built using [GLFW](https://www.glfw.org/), [GLAD](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [Assimp](https://github.com/assimp/assimp), [stb](https://github.com/nothings/stb), [Dear ImGui](https://github.com/ocornut/imgui), [OpenEXR](https://openexr.com/) and [nlohmann/json](https://github.com/nlohmann/json). Optional external content comes from [Khronos glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets) and [Poly Haven](https://polyhaven.com/); retain each asset's license and attribution.
