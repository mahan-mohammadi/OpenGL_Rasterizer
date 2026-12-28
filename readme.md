# OpenGL Real-Time Renderer

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C) ![OpenGL](https://img.shields.io/badge/OpenGL-4.3_Core-5586A4) ![Linux](https://img.shields.io/badge/platform-Linux-333333) ![Milestone](https://img.shields.io/badge/milestone-M10.8-248a65) ![Editor](https://img.shields.io/badge/editor-Dear_ImGui-7664ac)

A Linux-first C++20 real-time graphics engine and rendering research sandbox. Built around an explicit OpenGL forward pipeline, it combines physically based materials, hybrid reflections, optical effects, cinematic post-processing and an interactive scene editor.

![Neon Corridor — native renderer output](showcase/screenshots/m108_neon_1080p.png)

*Neon Corridor · M10.8 · Native 1920 × 1080 capture*

[Showcase](#showcase) · [Features](#features) · [Build](#build) · [Quick start](#quick-start) · [Editor](#scene-editor) · [Architecture](#rendering-architecture) · [Benchmarks](#benchmarks) · [Roadmap](#roadmap)

## Showcase

All images below are actual renderer output, captured at native 1920 × 1080 (16:9). No AI-generated imagery, upscaling or external rendering software.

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
| Physically based shading | Cook–Torrance GGX, metallic/roughness workflow, normal maps, emission, split-sum IBL |
| Advanced materials | Clearcoat, anisotropic GGX, Charlie sheen, approximate RGB thin-film iridescence |
| Optical materials | Screen-space transmission, Fresnel, Beer–Lambert absorption, rough refraction, RGB dispersion |
| Hybrid reflections | Mirrored-camera planar captures, cached box-projected cubemap probes, legacy SSR, half-resolution Hi-Z SSR, temporal stabilization |
| Shadows | Cascaded directional shadow maps, PCF, PCSS, cached point-light cubemap shadows |
| Post-processing | Scalable SSAO, Gaussian or multiscale bloom, ACES tone mapping, FXAA |
| Assets | Assimp OBJ/glTF/GLB import, per-mesh culling and sorting, alpha masking, Radiance HDR and optional OpenEXR environments |
| Editor | Dear ImGui, object selection, transforms, material and light editing, HDRI switching, undo/redo, JSON edit overlays |
| Engineering | RAII GPU resources, CPU worker pool, frustum culling, GPU timestamp queries, regression tests and reproducible captures |

## Build

Requires a C++20 compiler, CMake 3.20+, Ninja, an OpenGL 4.3 Core driver, GLFW, Assimp, GLM and stb. OpenGL 4.3 is required for the compute-shader, SSBO and image-load/store renderer paths. GLAD is bundled. Python 3 is used by the scene and capture tools.

**Arch Linux**

```bash
sudo pacman -Syu base-devel cmake ninja pkgconf glfw assimp glm stb python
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
# Hybrid reflections without screen-space artifacts on the marked floor
./build/renderer --scene reflection --planar --probes \
    --probe-size 256 --quality medium --fxaa --stats

# Advanced materials
./build/renderer --scene materials --ssao --quality high --fxaa

# Conservative baseline for Intel integrated graphics (default)
./build/renderer --scene world --quality low --profile-gpu --stats

# Glass and dispersion
./build/renderer --scene optics --bloom-pyramid --fxaa

# Architectural shadows
./build/renderer --scene temple --pcss --shadow-light-angle 2 \
    --bloom-pyramid --fxaa

# Dedicated temporal SSR (optional)
./build/renderer --scene reflection --planar --probes \
    --ssr-temporal --ssr-steps 16 --quality medium --fxaa
```

Built-in scenes: `demo`, `realistic`, `stylized`, `gallery`, `neon`, `cavern`, `temple`, `optics`, `reflection`, `materials`, `stress`. No external model downloads are required for these scenes.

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

The default quality preset is `low`; choose `medium`, `high` or `ultra` explicitly when the GPU has headroom. Record the actual framebuffer, GPU, driver and quality settings for comparisons. `--profile-gpu` exposes per-pass GPU timings.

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
assets/shaders/   GLSL rendering passes
external/        Third-party dependencies
scenes/          JSON launch configurations
showcase/        Native screenshots and demos
src/renderer/    Rendering, geometry, asset and resource systems
src/ui/          Editor and scene authoring
tests/           Shader smoke tests and launcher tests
tools/           Asset fetching, scene launching and capture tooling
```

## Roadmap

M10.1–M10.8 introduces optical materials, hybrid reflections, advanced PBR, quality presets, OpenEXR, GPU profiling, external scenes and interactive editing. Implemented does not imply exhaustive glTF conformance or regression coverage.

**Next: Milestone 11 — cinematic environments**

- Volumetric lighting and fog
- Atmospheric scattering and physically based skies
- Depth of field and cinematic cameras
- Volumetric clouds
- Integrated environment showcases

Current limitations include approximate single-interface transmission, screen-space reflection visibility limits, scene-defined planar reflectors, limited probe coverage, partial glTF material-extension import and edit-overlay persistence rather than fully standalone scene serialization. Object picking is bounds-based; undo/redo is limited to committed object edits.

## Credits and third-party assets

Built using [GLFW](https://www.glfw.org/), [GLAD](https://github.com/Dav1dde/glad), [GLM](https://github.com/g-truc/glm), [Assimp](https://github.com/assimp/assimp), [stb](https://github.com/nothings/stb), [Dear ImGui](https://github.com/ocornut/imgui), [OpenEXR](https://openexr.com/) and [nlohmann/json](https://github.com/nlohmann/json). Optional external content comes from [Khronos glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets) and [Poly Haven](https://polyhaven.com/); retain each asset's license and attribution.


## Procedural world systems (expanded roadmap)

The renderer now includes a deterministic CPU world-generation layer in `src/renderer/WorldFeatures.*`:

- Ridged multifractal heightfield generation and droplet-based hydraulic erosion.
- Nested geometry-clipmap ring data generation for terrain streaming prototypes.
- Deterministic foliage scattering and procedural city-block placement.
- Gerstner ocean displacement/normal evaluation and a bounded CPU particle simulation.
- A new `--scene world` scene that combines eroded terrain, a small procedural city, and foliage.
- The procedural environment shader adds a Rayleigh/Mie-inspired sky, static volumetric-style cloud approximation, sun aureole, and crepuscular shaft approximation.

These are useful foundations, not a claim that every listed effect is a production implementation. In particular, geometry clipmap data is not yet connected to a camera-following GPU terrain streamer; ocean waves and particles are CPU simulation primitives rather than renderer-managed GPU systems; cloud lighting is a cubemap approximation rather than temporally marched volumetrics. SSR, IBL, PBR, cascaded shadows, SSAO, HDR, bloom, and planar reflections remain part of the existing renderer.

Run the procedural showcase with:

```bash
./build/renderer --scene world --quality high
```

Build and test (requires GLFW, Assimp, GLM, and stb development packages):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Advanced GPU systems (experimental)

The OpenGL 4.3 path now includes an experimental compute subsystem for camera-following clipmap vertex generation, FFT ocean-field generation, volumetric cloud/smoke raymarching, screen-space contact darkening, camera-reprojection motion blur, screen-space diffusion, and GPU particle simulation/rendering. Use `--quality low|medium|high|ultra` to select conservative-to-heavy resource budgets. On Intel HD P530, start with `--quality low`. Run `./build/renderer --benchmark-advanced` for a fixed-camera, 240-frame advanced-world run with GPU timestamp profiling.

The clipmap and ocean are drawn in the procedural-world scene. Several effects still use simplified inputs and need additional production hardening (scene-depth-aware volumetrics, object motion vectors, calibrated SSS profiles, and measured target-hardware tuning). See `FEATURE_STATUS.md` for the exact implementation boundaries.
