# OpenGL Real-Time Renderer

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C) ![OpenGL](https://img.shields.io/badge/OpenGL-3.3_Core-5586A4) ![Platform](https://img.shields.io/badge/platform-Linux-lightgrey) ![Milestone](https://img.shields.io/badge/milestone-9_complete-success)

A Linux-first C++20 graphics renderer exploring physically based lighting, non-photorealistic shading and cinematic post-processing through a shared OpenGL forward pipeline. Built as a graphics programming project with procedural scenes, imported models, CPU parallelism, explicit GPU resource ownership and reproducible performance experiments.

## Showcase

| Physically based rendering | Stylized rendering |
| --- | --- |
| ![Realistic studio](showcase/screenshots/realistic_1080p.png) | ![Toon sanctuary](showcase/screenshots/stylized_1080p.png) |



### Cinematic Showcases

| Neon Corridor | Material Gallery |
|---|---|
| ![Neon](showcase/screenshots/neon.png) | ![Gallery](showcase/screenshots/gallery.png) |

| Crystal Cavern | Ancient Temple |
|---|---|
| ![Cavern](showcase/screenshots/cavern.png) | ![Temple](showcase/screenshots/temple.png) |


[Demo video](showcase/demo.mp4) · [4K PBR capture](showcase/screenshots/realistic_4k.png) · [4K Toon capture](showcase/screenshots/stylized_4k.png) · [Same-scene Toon comparison](showcase/screenshots/style_comparison_stylized_1080p.png)

| Scene | CLI | Focus |
| --- | --- | --- |
| Demo | `--scene demo` | Basic geometry and lighting |
| Realistic PBR Studio | `--scene realistic` | Metallic materials, IBL, shadows and transparency |
| Crystal Sanctuary | `--scene stylized --stylized` | Cel shading, outlines and rim lighting |
| Neon Corridor | `--scene neon` | Colored lights, emissive geometry and bloom |
| Material Gallery | `--scene gallery` | Metal and roughness variation under studio illumination |
| Crystal Cavern | `--scene cavern` | Faceted emissive crystals and multiscale glow |
| Ancient Temple | `--scene temple` | Classical architecture and contact-hardening shadows |
| Stress | `--scene stress` | Culling and CPU workload testing |

All built-in scenes can be rendered without external model downloads. Geometry selection and shading style are independent.

## Capabilities

- **Materials and lighting:** Cook–Torrance GGX metallic/roughness PBR, tangent-space normal maps, material AO and emission, directional and point lights, split-sum IBL with irradiance, prefiltered environment maps and a BRDF LUT.
- **Stylization:** Toon lighting bands, rim lighting, stencil-masked inverted-hull outlines and posterization.
- **Shadows:** Three 2048 × 2048 directional cascades with texel snapping, fixed-radius PCF or optional PCSS; cached point-light cubemap shadows with PCF.
- **Ambient occlusion:** Optional half-resolution SSAO using depth and geometric normals, 16 samples and bilateral filtering; applied to indirect diffuse lighting.
- **Post-processing:** Floating-point HDR targets, quarter-resolution Gaussian bloom or optional 1–6-level threshold-based multiscale bloom, exposure, ACES tone mapping, display gamma correction and optional FXAA.
- **Scene and assets:** Procedural meshes, Assimp model import (OBJ, glTF, GLB), texture loading through stb_image, Radiance HDR environments with procedural fallback, sorted alpha blending and double-sided materials.
- **Engineering:** Move-only RAII OpenGL resources, framebuffer resizing and validation, frustum culling, reusable CPU worker pool, debug views, screenshots, orbit capture and CPU/GPU telemetry.

## Build

Requirements: C++20 compiler, CMake 3.20+, OpenGL 3.3 Core, GLFW, Assimp, GLM and stb. GLAD is included in the repository.

Arch Linux:

```sh
sudo pacman -S cmake ninja glfw assimp glm stb
```

Ubuntu / Debian:

```sh
sudo apt install build-essential cmake ninja-build libglfw3-dev libassimp-dev libglm-dev libstb-dev
```

```sh
git clone https://github.com/mahan-mohammadi/OpenGL_Rasterizer.git
cd OpenGL_Rasterizer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/test_renderer
./build/renderer
```

For imported assets: `./build/renderer /path/to/model.glb`.

On supported NVIDIA hybrid systems, try `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia ./build/renderer` and check the reported GL renderer.

## Quick start

```sh
# Lightweight image-quality upgrade
./build/renderer --scene realistic --fxaa

# Cinematic emissive scene
./build/renderer --scene cavern --fxaa --bloom-pyramid \
    --bloom-levels 5 --bloom-strength 0.3 \
    --exposure 0.85 --ibl-intensity 0.15 --no-skybox

# Directional soft shadows
./build/renderer --scene temple --fxaa --pcss \
    --shadow-light-angle 2.0 --bloom-pyramid

# Inspect ambient occlusion
./build/renderer --scene realistic --ssao --inspect ao
```

### HDR environments

Download Radiance `.hdr` maps separately (for example from [Poly Haven](https://polyhaven.com/hdris), whose assets are CC0). OpenEXR is not currently supported. The following example uses [Studio Small 03](https://polyhaven.com/a/studio_small_03):

```sh
mkdir -p assets/hdri
curl -fL https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/1k/studio_small_03_1k.hdr \
    -o assets/hdri/studio_small_03_1k.hdr
./build/renderer --scene gallery --fxaa \
    --env assets/hdri/studio_small_03_1k.hdr \
    --exposure 0.8 --ibl-intensity 1.0 --no-skybox
```

Other tested environments: [Empty Warehouse 01](https://polyhaven.com/a/empty_warehouse_01) and [Industrial Sunset](https://polyhaven.com/a/industrial_sunset). Missing or unreadable maps fall back to the procedural HDR environment.

## Command-line reference

| Option | Description |
| --- | --- |
| `--scene NAME` | `demo`, `realistic`, `stylized`, `neon`, `gallery`, `cavern`, `temple`, `stress` |
| `--stylized` | Start in Toon mode |
| `--env PATH` | Equirectangular Radiance HDR environment |
| `--exposure X` | Exposure override (positive, clamped to 0.05–10) |
| `--ibl-intensity X` | Nonnegative environment lighting multiplier |
| `--no-skybox` | Hide environment background, retain IBL |
| `--fxaa` | Enable FXAA |
| `--ssao` | Enable SSAO |
| `--pcss` | Enable directional PCSS |
| `--shadow-light-angle X` | Light angular radius in degrees (0.1–8; default 2) |
| `--bloom-pyramid` | Select multiscale bloom instead of Gaussian |
| `--bloom-levels N` | Pyramid depth (1–6; default 5) |
| `--bloom-strength X` | Bloom strength (0–1) |
| `--no-bloom` | Disable bloom |
| `--width W --height H` | Requested window size; actual framebuffer can differ |
| `--threads N` | CPU worker count |
| `--stress N` | Stress scene object count |
| `--frames N` | Exit after N frames |
| `--stats` | Print performance telemetry |
| `--screenshot PATH` | Save PNG |
| `--record-demo DIR` | Capture showcase orbit sequence |
| `--wireframe` / `--normals` | Geometry diagnostic views |
| `--inspect NAME` | `final`, `shadow`, `hdr`, `bloom`, `normals`, `ao` |

SSAO, FXAA, PCSS and pyramid bloom are opt-in. Gaussian bloom remains the realistic preset's default; the Toon preset disables bloom. Runtime style changes can reset some exposure, bloom and environment settings.

### Keyboard controls

| Input | Action |
| --- | --- |
| W/A/S/D, Q/E | Fly horizontally, down/up |
| Shift | Faster movement |
| Mouse / scroll | Look / FOV |
| R | Reset camera |
| 1 / 2 / Tab | PBR / Toon / toggle |
| 3 or 0 | Final view |
| 4 or Z | Wireframe |
| 5 or N | Normals |
| 6 / 7 / 8 | Shadow / HDR / bloom inspection |
| F1 / F2 | Demo or imported model / stress scene |
| F3 / F4 | Realistic studio / crystal sanctuary |
| F12 | Screenshot |
| P | Telemetry |
| [ / ] | Exposure adjustment |
| Esc | Exit |

## Rendering architecture

```mermaid
flowchart TD
    A[Scene update and CPU culling] --> B[Directional and point-light shadows]
    B --> C{SSAO enabled?}
    C -->|Yes| D[Depth and normal prepass]
    D --> E[Half-resolution AO and bilateral filter]
    E --> F[Forward HDR opaque shading]
    C -->|No| F
    F --> G[Optional outlines, skybox and sorted transparency]
    G --> H[Gaussian or multiscale bloom]
    H --> I[Exposure, ACES, gamma and optional posterization]
    I --> J[Optional FXAA]
    J --> K[Display framebuffer]
```

The diagram describes the final-image path; debug views can bypass post-processing. PCSS changes shadow sampling during scene shading, not the number of geometry passes. The pyramid progressively downsamples the bright-pass buffer and accumulates filtered upsampled levels before compositing with the HDR scene.

| Component | Responsibility |
| --- | --- |
| `Renderer` | Pass orchestration, scene culling and draw submission |
| `RenderConfig` | Visual presets and effect settings |
| `Scene`, `Geometry` | Scene construction and procedural meshes |
| `Mesh`, `Model`, `Shader` | Geometry, asset and shader abstractions |
| `IBL` | Environment and split-sum lighting precomputation |
| `ShadowMap`, `PointShadowMap` | Directional cascades and point-light cubemaps |
| `SSAO` | Depth-normal prepass and occlusion filtering |
| `PostProcessor` | HDR composition, bloom and FXAA |
| `GLResource` | Resource ownership |
| `ThreadPool`, `Frustum` | CPU parallel work and visibility |

## Performance

Milestone 9 measurements on a ThinkPad P50 with Mesa Intel HD Graphics P530 (SKL GT2), actual framebuffer **1153 × 1254**, 300 frames per run. These are individual reported runs, not medians or guaranteed performance. Compare configurations within each scene; telemetry averaging and GPU clock variation can affect results.

### Realistic PBR Studio

| Configuration | FPS | CPU ms | GPU ms | Draws |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 47.63 | 1.06 | 20.60 | 209 |
| FXAA | 43.99 | 1.06 | 21.56 | 210 |
| SSAO | 37.51 | 1.29 | 26.24 | 242 |
| Both | 35.96 | 1.28 | 31.59 | 243 |

FXAA added 0.96 ms; SSAO alone added 5.64 ms. Combined overhead was higher than the sum of separate costs in this run. These measurements predate the bloom draw-count telemetry correction.

### Crystal Cavern — bloom comparison (FXAA enabled)

| Bloom | FPS | CPU ms | GPU ms | Draws |
| --- | ---: | ---: | ---: | ---: |
| Off | 89.48 | 0.77 | 10.13 | 100 |
| Gaussian | 76.81 | 0.80 | 13.33 | 110 |
| Pyramid 4 | 80.53 | 0.84 | 12.84 | 107 |
| Pyramid 5 | 80.06 | 0.84 | 12.76 | 109 |
| Pyramid 6 | 80.44 | 0.98 | 12.73 | 111 |

Six-level bloom reduced total reported GPU time by 0.60 ms (4.5%) versus Gaussian. Subtracting the no-bloom baseline gives an estimated 18.75% reduction in bloom-specific cost. Differences between pyramid depths are too small to rank confidently from one run.

### Ancient Temple — directional shadows (FXAA and five-level bloom)

| Shadow mode | FPS | CPU ms | GPU ms | Draws |
| --- | ---: | ---: | ---: | ---: |
| PCF | 119.71 | 0.62 | 9.19 | 89 |
| PCSS 0.5° | 94.69 | 1.11 | 12.29 | 89 |
| PCSS 2° | 95.04 | 0.68 | 10.90 | 89 |
| PCSS 4° | 95.90 | 0.68 | 9.34 | 89 |
| PCSS 8° | 85.62 | 0.59 | 13.81 | 89 |

At 2°, reported GPU overhead was 1.71 ms. Repeat the experiment before choosing settings based on timing alone.

### CPU parallelism — historical Milestone 6 results

Intel Xeon E3-1505M v5, 4 cores / 8 threads, Mesa P530, 1280 × 720, 50,000 dynamic objects (3,897 visible), 60 measured frames after 5 warmup frames.

| Threads | Update ms | Cull ms | Parallel CPU ms | Wall frame ms | FPS | Speedup | Efficiency |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 3.720 | 1.215 | 4.935 | 11.245 | 88.9 | 1.00× | 100% |
| 2 | 2.680 | 1.116 | 3.796 | 10.571 | 94.6 | 1.30× | 65.0% |
| 4 | 1.796 | 0.998 | 2.794 | 10.603 | 94.3 | 1.77× | 44.1% |
| 8 | 1.207 | 0.811 | 2.018 | 9.280 | 107.8 | 2.45× | 30.6% |

All four historical configurations reported identical output (`pxDiff=0`).

### Reproduce

```sh
./build/bench_multithreading 50000 60
mkdir -p benchmarks/m9
./build/renderer --scene realistic --fxaa \
    --width 1153 --height 1254 --frames 300 --stats \
    --screenshot benchmarks/m9/fxaa.png
```

Repeat with and without each effect, keeping the actual framebuffer, scene, camera and environment identical. For reliable comparisons, use repeated runs and report median timings. Animation can affect image comparisons.

## Verification

```sh
cmake --build build -j$(nproc) && ./build/test_renderer
```

All 14 reported checks passed at the end of Milestone 9, including resource lifetime, missing assets, telemetry, SSAO, FXAA, both bloom paths, style/debug switching, culling, camera/capture, original showcases, new showcases, PCSS and shadow/transparency regression coverage. Missing-asset warnings in this suite are intentional. A successful smoke test does not establish visual accuracy or optimal performance.

## Roadmap

- [x] M1–3: Core rasterization, camera, textures and model import
- [x] M4–5: PBR, Toon shading, shadows and HDR post-processing
- [x] M6: CPU parallelism and scaling benchmark
- [x] M7–8: Resource management, diagnostics, showcases and verification
- [x] M9.1: SSAO
- [x] M9.2: FXAA
- [x] M9.3: Neon Corridor and Material Gallery
- [x] M9.4: HDRI controls
- [x] M9.5: Multiscale bloom and Crystal Cavern
- [x] M9.6: Directional PCSS and Ancient Temple
- [ ] M10: Transmission/refraction, absorption and dispersion, SSR, advanced PBR materials, SSAO optimization, quality presets, EXR and per-pass profiling
- [ ] M11: Volumetric lighting, depth of field and atmospheric scattering
- [ ] M12: Procedural worlds and specialized relativistic rendering experiments

## Known limitations

SSAO has measurable GPU overhead and may exhibit self-occlusion or edge artifacts. FXAA can soften fine details and does not address temporal aliasing. PCSS is directional-only, uses bounded sampling and may show noise or cascade discontinuities; its full visual validation is pending. Glass currently uses alpha blending rather than physically modeled transmission. Crystal Cavern's emissive crystals are opaque. OpenEXR, screen-space reflections and volumetric effects are not implemented. The engine is intentionally a forward OpenGL renderer rather than a full scene editor or physics engine.

## Credits

External libraries: GLFW, GLAD, GLM, Assimp and stb. Optional HDR environments: [Poly Haven](https://polyhaven.com/) (CC0). See the respective upstream projects for their licensing terms.
