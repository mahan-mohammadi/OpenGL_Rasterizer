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

Download Radiance `.hdr` maps separately (for example from [Poly Haven](https://polyhaven.com/hdris), whose assets are CC0). OpenEXR RGB environments are supported when the optional OpenEXR 3 dependency is enabled (M10.5). The following example uses [Studio Small 03](https://polyhaven.com/a/studio_small_03):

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


### M10.2.5 — Dedicated half-resolution Hi-Z SSR (experimental)

`--ssr-hiz` selects a separate raster-only path; `--ssr` retains the legacy
forward re-shading path. The new path takes precedence when both are enabled.
During the opaque pass three optional RGBA16F attachments record view-space
normal/roughness, the existing AO-weighted indirect specular contribution and
its BRDF factor. Planar receivers keep their exact reflection and are excluded
from tracing. The opaque HDR/depth snapshot is captured after the skybox.
A conservative minimum-depth hierarchy is built into a padded power-of-two
R32F mip chain (sky depth outside the original viewport); each level is reduced
through a scratch FBO to avoid texture feedback. The half-resolution trace
walks projected cell boundaries, skips empty cells at coarse levels, descends
to the original depth for candidate hits, and stores premultiplied HDR radiance
and confidence. Normal-facing, thickness, silhouette and screen-edge checks
reject unreliable hits. A 3x3 joint bilateral reconstruction uses full-resolution
normal, depth and roughness to upsample. Composition subtracts only the weighted
original indirect specular and adds the weighted screen-space BRDF contribution;
direct lighting is not re-evaluated. Bloom is regenerated, then transmission
captures the composed scene if needed.

```bash
./build/renderer --scene reflection --fixed-camera --ssr-hiz --ssr-steps 16 --fxaa --stats
./build/renderer --scene reflection --fixed-camera --planar --probes --probe-size 256 --ssr-hiz --ssr-steps 16 --fxaa --stats
```

Telemetry: `Dedicated SSR: 1`, `HiZ passes` > 0, `SSR copies: 1`, `SSR draws: 0`
(the last counter counts only legacy geometry draws). No extra geometry lighting
pass. The Hi-Z step budget is four cell visits per `--ssr-steps` unit, capped
at 256 visits. Disabled, Toon, wireframe, outline and debug paths do not allocate
or use new frame targets until requested. On allocation/FBO failure the ordinary
reflection fallback remains, or legacy SSR if explicitly enabled. The shaders
are loaded at startup like other renderer shaders.

Design references: [AMD FidelityFX SSSR](https://github.com/GPUOpen-Effects/FidelityFX-SSSR)
and [McGuire and Mara, Efficient GPU Screen-Space Ray Tracing](https://jcgt.org/published/0003/04/04/).
This is an original GLSL 3.3 raster approximation, not an SDK port: no stochastic
sampling, temporal reprojection, tile classification, compute shaders or
multi-layer depth. It only traces rays away from the camera. Half-resolution
sampling can miss small surfaces; the conservative checks can suppress valid
hits. Additional full-resolution MRTs and padded Hi-Z scratch storage use memory
and bandwidth; speed improvement is not guaranteed. Mesa synthetic tests cover
odd-size padding, min reduction, a known hit, planar exclusion and specular-only
composition; full C++ and visual hardware tests remain pending.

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
  - [x] M10.3: Clearcoat, anisotropic GGX, sheen, approximate RGB iridescence and supported Assimp material factors (integration validation pending)
  - [x] M10.4: Scalable SSAO and quality budgets (hardware benchmarks pending)
  - [x] M10.5: Optional OpenEXR RGB environment input and asynchronous GPU stage profiling (EXR and full application integration pending)
- [ ] M11: Volumetric lighting, depth of field and atmospheric scattering
- [ ] M12: Procedural worlds and specialized relativistic rendering experiments

## Known limitations

SSAO has measurable GPU overhead and may exhibit self-occlusion or edge artifacts. FXAA can soften fine details and does not address temporal aliasing. PCSS is directional-only, uses bounded sampling and may show noise or cascade discontinuities; its full visual validation is pending. Legacy glass still uses alpha blending; the Optics Lab uses approximate screen-space transmission with no multilayer refraction or caustics. Crystal Cavern's emissive crystals are opaque. SSR is optional and limited to visible opaque geometry, with optional receiver-history temporal stabilization but no multi-bounce reflections. The EXR loader requires OpenEXR 3 and standard full-resolution RGB channels. Volumetric effects are not implemented. The engine is intentionally a forward OpenGL renderer rather than a full scene editor or physics engine.

## Credits

External libraries: GLFW, GLAD, GLM, Assimp and stb. Optional HDR environments: [Poly Haven](https://polyhaven.com/) (CC0). See the respective upstream projects for their licensing terms.

### M10.2.6 — Temporal stabilization for dedicated SSR (experimental)

`--ssr-temporal` enables the dedicated SSR path and a half-resolution temporal
resolve before its existing bilateral reconstruction. The pass reprojects the
receiver's reconstructed world position into the previous camera, checks stored
world normal, eye depth and roughness, and clamps accepted history to compatible
current 3x3 HDR radiance/confidence bounds. A current miss never inherits stale
radiance. Motion and mirror-like roughness reduce the history weight. Two
alternating pairs of RGBA16F textures store radiance/confidence and receiver
metadata (octahedral world normal, linear depth, roughness). This adds one draw
and 32 bytes per half-resolution pixel (about 11.1 MiB at 1153x1254), allocated
only on first use or resize. No change to planar/probe paths or legacy SSR.

```bash
./build/renderer --scene reflection --planar --planar-percent 75 --probes --probe-size 256 --ssr-temporal --ssr-steps 16 --fxaa --stats
```

Telemetry: `Temporal SSR: 1` means the resolve ran, `SSR history: 1` means
previous-frame history was available (not that every pixel accepted it).
History resets on resize, scene/shadow revision, disabling the pass, major camera
cuts, projection changes and relevant reflection/lighting settings. If the
optional shader or history FBO fails, the current-frame dedicated path remains.

Design reference: [AMD FidelityFX Reflection Denoiser](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/denoiser/).
This is an original conservative GLSL 3.3 surface-reprojection implementation,
not the FidelityFX denoiser. No motion vectors, reflected-hit reprojection,
stochastic sampling, variance-guided filtering or temporal supersampling yet.
Moving geometry should invalidate the scene revision; otherwise depth/normal
checks alone cannot fully prevent ghosting. Static deterministic reflections
will not gain extra spatial detail from this pass. It targets flicker during
camera movement, not the missing-geometry limitations of SSR. Keep planar and
local probe fallbacks enabled for quality. Synthetic Mesa tests cover cold
start, valid blending, disocclusion, normal/roughness rejection, HDR clamping,
current misses and translated-camera reprojection. Full application and motion
validation still required.


## M10.3–M10.5 — Advanced materials, scalable quality and profiling

### Advanced Material Lab

```sh
./build/renderer --scene materials --fixed-camera --fxaa --stats
```

Four columns compare unmodified materials (front row) with clearcoat, anisotropic
GGX, Charlie-distribution sheen and RGB thin-film interference (back row).
Clearcoat adds a separate dielectric reflection lobe, with Fresnel attenuation
of the underlying base. Anisotropy uses a rotated tangent frame and correlated
Smith visibility for direct light; environment sampling uses an approximate bent
reflection direction. The sheen uses a Charlie distribution with approximate
energy compensation and grazing-angle IBL. The thin film evaluates interference
at three representative wavelengths using an effective dielectric substrate; it
is not spectral rendering or a full complex-IOR conductor model. Materials default
to the original base BRDF. Dedicated SSR replaces only the base specular lobe;
anisotropic receivers use environment/probe/planar fallback in dedicated mode.

Assimp imports clearcoat, sheen and anisotropy factors (including rotation when
exposed by the installed version), and emissive intensity where available.
Extension textures, a separate clearcoat normal, imported iridescence and full
glTF extension conformance are not implemented. No extra texture units are used.

### Quality budgets

| Preset | SSAO geometry scale | AO samples | Planar scale | Probe face | SSR steps | Bloom levels |
|---|---:|---:|---:|---:|---:|---:|
| low | 50% | 8 | 50% | 64 | 8 | 3 |
| medium | 75% | 12 | 75% | 128 | 16 | 4 |
| high | 100% | 16 | 100% | 256 | 32 | 5 |
| ultra | 100% | 16 | 100% | 256 | 64 | 6 |

`--quality low|medium|high|ultra` selects budgets, not effects. Explicit flags
such as `--ssao-percent 75`, `--ssao-samples 12`, `--planar-percent 100`,
`--probe-size 256` and `--ssr-steps 32` override presets. SSAO uses an AO target
half the geometry resolution on each axis, and 3x3 filtering at up to 12 samples
or 5x5 above that. Reduced-resolution geometry and linear final upsampling can
lose thin details; compare against 100% geometry at a fixed camera.

```sh
./build/renderer --scene reflection --fixed-camera --planar --probes \
    --ssao --quality medium --fxaa --profile-gpu --stats --frames 300
```

### OpenEXR environment input

Install OpenEXR 3 development files and rerun CMake; it is detected automatically.
Use `-DRENDERER_ENABLE_OPENEXR=OFF` to build without it. Radiance HDR remains
supported. The loader expects standard RGB channels, handles non-zero data-window
origins and flips rows consistently with the Radiance loader. It sanitizes values
for the existing half-float environment target. Arbitrary EXR channel layouts,
deep images, multipart selection and chromaticity conversion are not provided.
The existing warning/procedural-environment fallback remains in place on load errors.

```sh
cmake -S . -B build -DRENDERER_ENABLE_OPENEXR=ON
cmake --build build -j
./build/renderer --scene materials --env assets/hdri/studio_small_03_4k.exr --fxaa --stats
```

### Per-stage GPU timings

`--profile-gpu --stats` prints timestamp intervals for shadows, SSAO, probe bake,
planar capture, opaque rendering (including skybox), SSR, transparency (including
transmission capture) and post-processing. Four query slots are used; if all are
pending, the profiler skips a sample rather than blocking. Results refer to the
latest completed profiled frame and need not match the total frame timer's sample.
Intervals include commands between markers, not isolated shader timings or CPU
wall time; cached/skipped passes may have near-zero intervals.

### Validation

```sh
python3 tests/ssr_mesa_smoke.py
cc -O0 -Iexternal/glad/include -c external/glad/src/gl.c -o /tmp/renderer-glad.o
c++ -std=c++20 -Iexternal/glad/include -Isrc tests/gpu_profiler_smoke.cpp /tmp/renderer-glad.o -ldl -o /tmp/renderer-profiler-test
MESA_GL_VERSION_OVERRIDE=3.3 /tmp/renderer-profiler-test
./build/test_renderer
```

The Mesa EGL tests exercise the production shader functions, previous reflection
paths, material toggles/rotation/color/thickness and SSAO sample/filter variants.
The standalone C++ EGL profiler test checks real timestamp queries while the old
elapsed query is active. The no-OpenEXR translation unit also compiles. Full C++
configuration is blocked in the packaging environment by unavailable GLFW/GLM/
Assimp/stb/OpenEXR development packages; the OpenEXR-enabled path, full integration,
visual quality and hardware performance require local testing.

References: [Filament material system](https://google.github.io/filament/Filament.html),
[Khronos glTF PBR](https://www.khronos.org/gltf/pbr),
[OpenEXR C++ documentation](https://openexr.com/en/latest/ReadingAndWritingImageFiles.html),
[OpenGL timer queries](https://wikis.khronos.org/opengl/Timer_Query).

## M10.6 — External scene integration (first stage)

Imported static meshes now have individual render items, bounds and material
classification; they participate in existing frustum culling and transparent
sorting. Assimp pretransforms mesh vertices while retaining hierarchy rather
than merging the whole scene by material. Imported cameras are framed using
actual framebuffer aspect and scene bounds, with scale-aware clipping. Imported
scenes use neutral directional light and IBL instead of colored demo lights.
Explicit model loading fails loudly rather than silently displaying the demo.

Supported glTF alpha MASK materials discard in the main, directional/point
shadow and SSAO geometry shaders; BLEND materials enter the transparent pass.
Transmission, IOR and volume thickness factors are imported when supported by
the installed Assimp headers. Double-sided main shading honors the material.

Download four real Khronos sample assets (license/credit files retained):

```sh
python3 tools/scene.py fetch
python3 tools/scene.py run scenes/sponza.json
python3 tools/scene.py run scenes/carconcept.json
python3 tools/scene.py run scenes/antiquecamera.json
python3 tools/scene.py run scenes/toycar.json
```

The launcher uses Python standard library JSON, invokes the executable directly,
and accepts root-relative or absolute paths. Use `--dry-run` to inspect arguments.
Config keys: `model`, optional `environment`, `quality`, `eye`, `target`,
`sun_intensity`, `ibl_intensity`, `exposure`, and `flags`. Camera coordinates are
in original model units. Direct CLI supports `--camera-eye X Y Z`,
`--camera-target X Y Z`, `--sun-intensity N` and experimental `--auto-probe`.
The latter creates one bounds-derived probe; it is not automatically suitable
for every interior or reflective object. The imported asset checkout is ignored
by Git. See each upstream model README for redistribution terms.

Remaining: authored camera/light import, full glTF extension textures, LOD,
asset browser, ImGui editor, per-object probe assignment, alpha-tested outlines,
accurate triangle-level transparency sorting and real-scene visual validation.
No external assets are bundled. Full C++ integration requires local dependencies.

Tests: `python3 tests/test_scene_launcher.py`, `python3 tests/import_mask_mesa_smoke.py`,
`python3 tests/ssr_mesa_smoke.py`, `./build/test_renderer`.
References: https://github.com/KhronosGroup/glTF-Sample-Assets and
https://github.com/assimp/assimp/blob/master/include/assimp/config.h.in.


## M10.7 — Optional Dear ImGui scene editor

The editor uses the official GLFW/OpenGL3 backends with GLSL 330. It is built only
when requested, and is displayed only with `--ui`; non-UI benchmark runs retain
 their original rendering path. Use a local Dear ImGui source checkout to avoid
network downloads (v1.91.9 is the default fetched release).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRENDERER_ENABLE_UI=ON
cmake --build build -j
./build/renderer --scene materials --ui --profile-gpu
python3 tools/scene.py fetch Sponza CarConcept
python3 tools/scene.py run scenes/sponza.json --ui
python3 tools/scene.py run scenes/carconcept.json --ui
```

For an existing source checkout, append `-DIMGUI_DIR=/absolute/path/to/imgui`
to the configure command. F10 switches between the editor and fly camera; F12
captures the scene without UI. The editor offers model selection/loading,
camera framing, exposure, sun intensity, IBL, rendering quality, SSAO,
reflection modes, debug views and GPU timings. Model import failures retain the
previous scene. Imported scene replacement increments the cache generation so
shadow maps, probes and temporal SSR history are invalidated.

The existing asset downloader can now fetch selected models without dropping
other sparse-checkout entries. Authored cameras/lights, full glTF extension
textures, LOD and persistent scene editing remain future work.

Validation: Python scene-launcher tests and patch application checks pass.
Full C++/ImGui runtime verification requires a machine with GLFW, GLM, Assimp,
stb and Dear ImGui sources; external scene renders are not bundled.
