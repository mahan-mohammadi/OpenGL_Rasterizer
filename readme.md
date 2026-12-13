# OpenGL Real-Time Renderer

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C) ![OpenGL](https://img.shields.io/badge/OpenGL-3.3_Core-5586A4) ![Platform](https://img.shields.io/badge/platform-Linux-lightgrey) ![Milestone](https://img.shields.io/badge/milestone-10.2_integration-blue)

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
| Optics Lab | `--scene optics` | Clear, absorbing, rough and dispersive glass |
| Reflection Lab | `--scene reflection` | Emissive columns, chrome spheres and three floor roughness levels |
| Stress | `--scene stress` | Culling and CPU workload testing |

All built-in scenes can be rendered without external model downloads. Geometry selection and shading style are independent.

## Capabilities

- **Materials and lighting:** Cook–Torrance GGX metallic/roughness PBR, tangent-space normal maps, material AO and emission, directional and point lights, split-sum IBL with irradiance, prefiltered environment maps and a BRDF LUT.
- **Screen-space reflections (M10.2):** Optional view-space ray marching, depth-crossing refinement, roughness filtering and environment fallback in a depth-equal opaque re-shading pass.
- **Transmission (M10.1):** Screen-space dielectric refraction, Beer–Lambert attenuation, IOR-derived Fresnel, rough transmission and approximate RGB dispersion using a separate opaque HDR snapshot.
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

# Optics lab: compare glass against the original alpha-blend approximation
./build/renderer --scene optics --fxaa --bloom-pyramid
./build/renderer --scene optics --fxaa --bloom-pyramid --no-transmission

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
| `--scene NAME` | `demo`, `realistic`, `stylized`, `neon`, `gallery`, `cavern`, `temple`, `optics`, `stress` |
| `--stylized` | Start in Toon mode |
| `--env PATH` | Equirectangular Radiance HDR environment |
| `--exposure X` | Exposure override (positive, clamped to 0.05–10) |
| `--ibl-intensity X` | Nonnegative environment lighting multiplier |
| `--no-skybox` | Hide environment background, retain IBL |
| `--fxaa` | Enable FXAA |
| `--ssr` | Enable screen-space reflections (off by default) |
| `--ssr-steps N` | Ray-march samples (8–64, default 32); requires `--ssr` |
| `--probes` | Enable a cached local HDR reflection probe in scenes with a probe definition |
| `--probe-size N` | Cubemap face size (64, 128, 256; default 128) |
| `--planar` | Enable horizontal planar reflection capture on marked floor panels |
| `--planar-percent N` | Planar capture resolution (25–100%, default 100) |
| `--ssao` | Enable SSAO |
| `--pcss` | Enable directional PCSS |
| `--shadow-light-angle X` | Light angular radius in degrees (0.1–8; default 2) |
| `--bloom-pyramid` | Select multiscale bloom instead of Gaussian |
| `--bloom-levels N` | Pyramid depth (1–6; default 5) |
| `--bloom-strength X` | Bloom strength (0–1) |
| `--no-transmission` | Disable screen-space glass; use alpha fallback |
| `--no-bloom` | Disable bloom |
| `--width W --height H` | Requested window size; actual framebuffer can differ |
| `--threads N` | CPU worker count |
| `--stress N` | Stress scene object count |
| `--frames N` | Exit after N frames |
| `--fixed-camera` | Keep the scene camera fixed; ignore interactive camera and scene input (Escape still exits; demo orbit unchanged) |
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
    F --> G[Optional outlines and skybox]
    G --> T{Visible transmissive material?}
    T -->|Yes| U[Copy HDR color and depth; generate color mips]
    U --> V[Sorted transparency and refraction]
    T -->|No| V
    V --> H[Gaussian or multiscale bloom]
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

### M10.1 — Optics Lab

The four samples, left to right, demonstrate clear glass, green absorption,
frosted glass and RGB dispersion. The patterned wall provides a reference for
refraction. The feature is enabled by default for explicitly transmissive PBR
materials; the existing scenes retain their original material values.

To define a procedural glass material:

```cpp
MaterialParams glass;
glass.metallic = 0.0f;
glass.albedo = glm::vec3(1.0f);
glass.roughness = 0.04f;
glass.transmission = 1.0f;
glass.ior = 1.5f;
glass.thickness = 1.0f;
glass.attenuationColor = {0.15f, 0.8f, 0.45f};
glass.attenuationDistance = 1.5f;
glass.dispersion = 0.04f;
```

Transmission reduces diffuse lighting while retaining specular reflections.
The shader uses Snell refraction and projects a thickness-based ray endpoint
into a copy of the opaque HDR image. Fresnel weights reflection and
transmission; Beer–Lambert attenuation uses `pow(attenuationColor,
pathLength / attenuationDistance)`. Roughness selects a mip level, and
optional dispersion samples red and blue with different IORs. A depth check
rejects foreground samples; offscreen samples use the prefiltered environment.
Only one color/depth snapshot is captured per eligible frame; textures are
allocated lazily and resized on demand. The `HDR copies` statistic counts
snapshot pairs, not individual GL copy calls.

This is a single-interface approximation, not volumetric ray tracing. It does
not support internal reflections, accurate exit surfaces, overlapping glass,
caustics, imported glTF transmission extensions or wavelength-resolved optics.
Toon and diagnostic views use the alpha fallback. The M9 alpha materials are
unchanged.

## Screen-space reflections (M10.2)

```bash
./build/renderer --scene reflection --fxaa --stats
./build/renderer --scene reflection --fxaa --ssr --ssr-steps 16 --stats
./build/renderer --scene neon --fxaa --ssr --ssr-steps 32
./build/renderer --scene optics --ssr --fxaa --stats
```

SSR captures the opaque HDR color (with mipmaps) and depth after the skybox,
then re-shades potentially glossy opaque items with `GL_EQUAL` and depth writes
disabled. In M10.2.2 rays traverse a clipped projected segment with
perspective-correct depth, detect front-to-back depth crossings,
refine hits with seven binary subdivisions, reject excessive depth thickness,
and fade near edges, at distance and for rough surfaces. The hit radiance
replaces the prefiltered IBL specular sample, retaining the BRDF and Fresnel
weighting. The original environment is used on misses. When both SSR and glass
are enabled, a second capture after SSR provides the updated opaque background
for transmission. `SSR copies`, `SSR draws` and `HDR copies` (transmission)
report the extra snapshot pairs and draw calls. No extra snapshot is allocated
or copied for SSR when disabled. The new pass is disabled in Toon, wireframe
and existing diagnostic modes. This forward-compatible first implementation
repeats opaque lighting for eligible objects and is more expensive than a
purpose-built deferred or tiled SSR pass. It cannot see offscreen geometry,
transparent objects or multiple reflection bounces; thin geometry and depth
discontinuities can cause missed hits or artifacts. Roughness filtering is an
approximation, not stochastic glossy reflection tracing.

### M10.2.1: reflection quality refinement

The initial Reflection Lab screenshots showed streaking at sphere silhouettes,
step-shaped column reflections and abrupt SSR-to-IBL transitions. The revised
shader uses a local four-neighbor depth-continuity confidence, tighter hit
thickness, two additional binary subdivisions, wider screen-edge and distance
fades and slightly stronger roughness-dependent mip filtering. These changes
are heuristics; they can suppress legitimate reflections near depth edges and
cannot reconstruct hidden or off-screen geometry. Additional samples may affect
GPU time. The SSR-disabled path is unchanged.

Use `--fixed-camera` for repeatable comparisons; confirm the actual framebuffer
size is identical across runs. For example:

```bash
./build/renderer --scene reflection --fixed-camera --ssr --ssr-steps 16 --fxaa --frames 300 --stats --screenshot ssr-refined.png
```

### M10.2.2: projected traversal and silhouette filtering

The second refinement replaces uneven world-space steps with a bounded,
screen-space segment traversal. Clip near/far and viewport bounds before
sampling, reconstruct eye depth and distance with reciprocal clip W, and
refine crossings in projected coordinates. This is a fixed-budget trace,
not exhaustive per-pixel DDA; thin objects can still be skipped. A wider
three-pixel depth-continuity footprint softens confidence near silhouettes.
Four neighboring HDR taps are weighted by their depth agreement with the
hit, and unsupported taps fade toward the environment. Mipmap filtering is
still approximate and can mix depth layers at higher roughness. The stricter
hit acceptance can hide some real reflections; the wider filter adds texture
reads and is not guaranteed to improve GPU time. SSR-off behavior is unchanged.

The shader compiles and links on Mesa OpenGL 3.3 and passes the synthetic
GPU tests at 8, 16, 32 and 64 steps, including an intersection before an
out-of-view endpoint and a soft confidence reduction near a wider depth cliff.
Run `python3 tests/ssr_mesa_smoke.py` from the repository root to reproduce.
Real-scene validation on the P530 is pending; this is not a guarantee of
artifact-free reflections. Use 32 steps for the first fixed-camera comparison.

### M10.2.3 — Hybrid planar reflections

The Reflection Lab floor can now use a single mirrored-camera HDR render
instead of screen-space intersections. The three coplanar receivers share one
texture. Geometry is independently culled in the reflected frustum, receivers
are excluded to prevent recursion, and a hardware clip plane rejects geometry
below world y=0. Reflection sampling is projective, uses roughness-dependent
mipmaps, and replaces the environment radiance within the existing PBR BRDF.
Optional SSR is restricted to other glossy objects when the capture is active.

```sh
./build/renderer --scene reflection --fixed-camera --planar --fxaa --stats
./build/renderer --scene reflection --fixed-camera --planar --planar-percent 50 --fxaa --stats
./build/renderer --scene reflection --fixed-camera --planar --ssr --ssr-steps 16 --fxaa --stats
```

Design references (independent C++/GLSL implementation):

- [three.js Reflector source](https://github.com/mrdoob/three.js/blob/dev/examples/jsm/objects/Reflector.js): reflected camera, capture target, clipping, recursion avoidance.
- [Unreal planar reflections](https://dev.epicgames.com/documentation/unreal-engine/planar-reflections?application_version=4.27): additional scene rendering for planar mirrors.
- [Unity HDRP reflection hierarchy](https://docs.unity.cn/Packages/com.unity.render-pipelines.high-definition%4014.0/manual/Reflection-in-HDRP.html): fallback between reflection sources.
- [AMD FidelityFX SSSR](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/stochastic-screen-space-reflections/): reference for future dedicated SSR radiance, hierarchical depth and denoising stages; not a direct SDK integration.

Current scope: one horizontal plane at y=0, marked procedural receivers,
opaque capture geometry only, existing main-camera shadow cascades reused,
no recursive mirrors or true roughness convolution. Curved surfaces still use
IBL/optional experimental SSR. Full-resolution capture is the quality default;
reduce capture resolution to trade quality for GPU cost. Planar capture and
projection/clipping were tested in synthetic Mesa GL 3.3 tests; full C++ and
real-scene validation are pending. Telemetry reports `Planar captures` and
`Planar draws`. With planar disabled the existing path is retained.

### M10.2.4 — Cached local reflection probes

The Reflection Lab defines one static, axis-aligned probe volume. Six 90-degree
HDR views capture opaque static geometry and the environment. Receiver spheres
are excluded to prevent self-reflection; transparent and animated items are not
captured. The cubemap is then convolved into five roughness levels using the
existing GGX importance-sampling shader (128 samples for probe filtering, 512 for
global IBL). Separate capture and filtered textures prevent read/write feedback.
Box-projected lookup corrects for the offset between the shaded point and probe
origin, with smooth blending into global IBL near the influence-volume boundary.
Planar and SSR hits replace or blend over that local/global fallback; indirect
diffuse lighting remains global. A scene revision, probe size or IBL intensity
change invalidates the cache; ordinary camera movement does not. Directional
shadows are omitted during probe baking to avoid view-dependent cascade artifacts.
The fourth point-shadow sampler is reused only when its light does not cast a
shadow, preserving the OpenGL 3.3 minimum of 16 fragment texture units; otherwise
local probes fall back to global IBL. No multi-probe blending, per-object capture,
dynamic receiver reflections, occlusion correction or disk baking yet.

```bash
./build/renderer --scene reflection --fixed-camera --probes --probe-size 128 --fxaa --stats
./build/renderer --scene reflection --fixed-camera --planar --probes --fxaa --stats
./build/renderer --scene reflection --fixed-camera --planar --probes --ssr --ssr-steps 16 --fxaa --stats
```

The first probe frame reports six `Probe faces` and capture/filter `Probe draws`.
Subsequent static frames should report `Probe active: 1`, `Probe faces: 0`,
`Probe draws: 0`. Run `python3 tests/ssr_mesa_smoke.py` for Mesa shader regressions;
`test_renderer` includes capture, cache invalidation and planar coexistence checks.
Shader tests passed on Mesa llvmpipe; C++ build and P530 visual validation pending.

Design references: [Unity Reflection Probe](https://docs.unity3d.com/es/current/Manual/class-ReflectionProbe.html),
[Filament specular IBL](https://google.github.io/filament/Filament.html),
[three.js cubemap capture example](https://github.com/mrdoob/three.js/blob/dev/examples/webgl_materials_cubemap_render_to_mipmaps.html).


Reported M10.2 Reflection Lab measurements on Mesa Intel HD Graphics P530,
1153 × 1254, 300 frames per run (before M10.2.1):

| SSR steps | FPS | GPU ms | SSR draws |
|---|---:|---:|---:|
| Off | 86.25 | 12.11 | 0 |
| 8 | 44.74 | 26.11 | 6 |
| 16 | 42.85 | 23.04 | 6 |
| 32 | 36.05 | 27.36 | 6 |
| 64 | 28.14 | 36.63 | 6 |

These are single-run results, with differing viewpoints visible in the
screenshots. M10.2.1 performance and real-scene visual quality are not yet measured.

### Verification status

M10.2 shaders compiled and linked on Mesa OpenGL 3.3; snapshot operations were
checked in a surfaceless EGL context. A synthetic depth-plane GPU test exercised
a known hit, rough-surface, offscreen and sky-depth fallbacks. M10.2.1 additionally
passes synthetic depth-cliff, sky-silhouette and continuous-slope tests. The
original M10.2 ran on the P530; the M10.2.1 C++ build and visual regression
remain to be run on a development machine with GLFW, GLM, Assimp and stb.

The first user-reported M10.1 benchmark (1153 × 1254, 120.11 FPS enabled,
128.03 FPS disabled) lacked the `HDR copies` field and reported 5 total items
rather than the 39-item Optics Lab in this source. Treat those measurements as
unverified for transmission until the rebuilt executable reports the expected
scene and counters.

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

### M10.1 verification status

The updated scene shader pair compiled and linked on Mesa 25.0.7 llvmpipe with
an OpenGL 3.3 core context. HDR color copying, mip generation and copying a
packed depth/stencil buffer into a depth texture were exercised without GL
errors in an isolated EGL context. The new `test_renderer` regression case
checks glass/fallback pixel differences, one snapshot per eligible frame,
resize behavior and Toon fallback. The full C++ build and this regression case
have **not yet been run**: the development environment lacked GLFW, GLM,
Assimp and stb, and package downloads were unavailable. No M10 performance
measurements or showcase screenshots are claimed yet.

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
- [ ] M10: Advanced materials and screen-space optics
  - [x] M10.1: Screen-space transmission/refraction, absorption, approximate dispersion and Optics Lab implementation (full integration test pending)
  - [x] M10.2: Screen-space reflections and Reflection Lab (runtime benchmark reported; M10.2.1 refinement pending real-scene validation)
  - [ ] M10.3: Advanced PBR material layers and asset import
  - [ ] M10.4: SSAO optimization and quality presets
  - [ ] M10.5: OpenEXR and per-pass profiling
- [ ] M11: Volumetric lighting, depth of field and atmospheric scattering
- [ ] M12: Procedural worlds and specialized relativistic rendering experiments

## Known limitations

SSAO has measurable GPU overhead and may exhibit self-occlusion or edge artifacts. FXAA can soften fine details and does not address temporal aliasing. PCSS is directional-only, uses bounded sampling and may show noise or cascade discontinuities; its full visual validation is pending. Legacy glass still uses alpha blending; the Optics Lab uses approximate screen-space transmission with no multilayer refraction or caustics. Crystal Cavern's emissive crystals are opaque. SSR is optional and limited to visible opaque geometry, with no temporal accumulation or multi-bounce reflections. OpenEXR and volumetric effects are not implemented. The engine is intentionally a forward OpenGL renderer rather than a full scene editor or physics engine.

## Credits

External libraries: GLFW, GLAD, GLM, Assimp and stb. Optional HDR environments: [Poly Haven](https://polyhaven.com/) (CC0). See the respective upstream projects for their licensing terms.
