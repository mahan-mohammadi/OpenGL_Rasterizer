# OpenGL Real-Time Renderer

A C++20 real-time 3D rasterization renderer built from the ground up on Linux using OpenGL 3.3 Core. The renderer supports both **physically based realistic rendering** and **stylized toon rendering** through a single unified, configuration-driven pipeline rather than separate rendering engines.

---

## Features

- **Core Graphics Pipeline (OpenGL 3.3 Core):** Custom shader compilation/linking, VAO/VBO/EBO mesh abstraction, depth testing, and face culling.
- **Interactive 3D Camera:** Free-fly camera with keyboard movement, mouse look, and scroll-wheel FOV zoom.
- **Asset Loading:** Multi-mesh 3D model importing (`.glb`, `.gltf`, `.obj`, etc.) via Assimp with texture and embedded image loading via `stb_image`.
- **Dual Visual Styles (`RenderConfig`):**
  - **Realistic Mode (PBR):** Cook-Torrance GGX metallic-roughness shading, tangent-space normal mapping, split-sum Image-Based Lighting (IBL) with procedural HDR sky or equirectangular `.hdr` environments, directional and point lighting, HDR rendering (`GL_RGBA16F`), quarter-resolution ping-pong Gaussian bloom, ACES filmic tone mapping, and sRGB gamma correction.
  - **Stylized Mode (Toon):** Quantized cel-shading bands, IBL-tinted ambient lighting, rim lighting, stencil-masked clip-space inverted-hull outlines, and configurable post-gamma posterization.
- **Shadow Mapping:** 3-cascade directional Cascaded Shadow Maps (`GL_TEXTURE_2D_ARRAY`, 2048x2048 per cascade with texel snapping and 3x3 PCF) plus dynamic omnidirectional point-light cubemap shadow maps (`GL_TEXTURE_CUBE_MAP`, 20-sample PCF) with dirty-version caching for static scenes.
- **Transparency & Alpha Blending:** Separate opaque (front-to-back Early-Z) and transparent (back-to-front painter's order) render queues with `GL_BLEND` and double-sided material support.
- **HDR Post-Processing Pipeline:** Multi-target HDR framebuffer (`COLOR_ATTACHMENT0` scene + `COLOR_ATTACHMENT1` bright pass) with `GL_DEPTH24_STENCIL8` attachment and automatic window resize handling.

---

## Showcase

### Demonstration Video

<video src="showcase/demo.mp4" controls muted loop width="100%"></video>

[Watch / Download 720p Demonstration Video (`showcase/demo.mp4`)](showcase/demo.mp4)

### Visual Style Comparison (Same Scene & Renderer)

| Realistic PBR Mode | Stylized Toon Mode |
|---|---|
| ![Realistic PBR Studio (1080p)](showcase/screenshots/realistic_1080p.png) | ![Realistic Scene in Stylized Toon Mode (1080p)](showcase/screenshots/style_comparison_stylized_1080p.png) |

### Stylized Crystal Sanctuary

![Stylized Crystal Sanctuary (1080p)](showcase/screenshots/stylized_1080p.png)

- **4K Captures:** [Realistic PBR Studio (3840x2160)](showcase/screenshots/realistic_4k.png) · [Stylized Crystal Sanctuary (3840x2160)](showcase/screenshots/stylized_4k.png)

---

## Rendering Pipeline

Both realistic and stylized scenes execute through `Renderer` across a unified forward pipeline:

1. **Shadow Passes *(cached when static)*:** Renders 3-cascade directional depth into `ShadowMap` (`depth.vert` / `depth.frag`) and omnidirectional depth for shadow-casting point lights into `PointShadowMap` (`point_depth.vert` / `point_depth.frag`) whenever scene geometry, camera frustum, or light positions change.
2. **HDR Geometry Pass (Opaque):** Renders opaque `Scene` items front-to-back into a floating-point framebuffer (`scene.vert` / `scene.frag`) with tangent-space normal/metallic-roughness/AO/emissive maps, split-sum IBL (`uIrradianceMap`, `uPrefilterMap`, `uBrdfLUT`), CSM + point-light PCF shadows, and bright-pass extraction above `bloomThreshold`. When outlines are enabled, this pass also writes a mask to the stencil buffer.
3. **Outline Pass *(Stylized mode)*:** Renders front-culled, clip-space extruded opaque geometry (`outline.vert` / `outline.frag`) masked against the stencil buffer so outlines never overwrite mesh interiors.
4. **Skybox Pass *(Realistic mode)*:** Renders the precomputed HDR environment cubemap (`skybox.vert` / `skybox.frag`) into the HDR framebuffer behind opaque geometry.
5. **Transparent Pass:** Renders alpha-blended items back-to-front over opaque geometry and the skybox using `GL_SRC_ALPHA` / `GL_ONE_MINUS_SRC_ALPHA` blending.
6. **Bloom Pass *(Realistic mode)*:** Applies a separable two-pass Gaussian blur (`fullscreen.vert` / `blur.frag`) at quarter resolution using ping-pong framebuffers.
7. **Post-Processing Pass:** Draws a fullscreen triangle (`fullscreen.vert` / `postprocess.frag`) to the default framebuffer, combining bloom, exposure, ACES tone mapping, sRGB gamma correction, and optional posterization.

---

## Dependencies

- **Compiler:** C++20 compatible compiler (GCC or Clang)
- **Build System:** CMake 3.20+ (with Ninja or Make)
- **Libraries:**
  - `glfw3` (3.3+)
  - `assimp`
  - `glm`
  - `stb` (`stb_image.h`)
  - `GLAD` (vendored in `external/glad`)

### Example Package Installation (Arch Linux)

```bash
sudo pacman -S cmake ninja glfw assimp glm stb
```

### Example Package Installation (Ubuntu / Debian)

```bash
sudo apt install cmake ninja-build libglfw3-dev libassimp-dev libglm-dev libstb-dev
```

---

## Build & Run

### Configure and Build (Release)

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

*(Omit `-G Ninja` if you prefer GNU Make.)*

### Run Default Demo Scene (PBR / Toon Cubes)

```bash
./build/renderer
```

### Run with an Imported 3D Model

```bash
./build/renderer /path/to/model.glb
```

### Run Multithreading Scaling Benchmark (Release)

```bash
./build/bench_multithreading 50000 60
```

Optional CLI flags for `./build/renderer`: `--scene <demo|realistic|stylized|stress>`, `--env /path/to/environment.hdr` (equirectangular HDR IBL map), `--stylized` (start in Stylized Toon mode), `--threads N` (worker pool thread count), `--stress N` (load `N`-object benchmark scene), `--width W --height H` (window resolution, e.g. 1920x1080 or 3840x2160), `--screenshot out.png` (save PNG capture), `--record-demo dir` (capture 180-frame showcase orbit sequence), `--wireframe`, `--normals`, `--inspect <final|shadow|hdr|bloom>`, `--stats` (print telemetry on exit), and `--frames N` (render `N` frames and exit).

### Run Milestone 7 Verification Suite

```bash
./build/test_renderer
```

### Hybrid GPU Laptops (NVIDIA PRIME Offload on Linux)

On Optimus / hybrid-graphics systems, launch with NVIDIA PRIME offload variables to ensure OpenGL uses the discrete GPU instead of the integrated GPU:

```bash
__NV_PRIME_RENDER_OFFLOAD=1 \
__GLX_VENDOR_LIBRARY_NAME=nvidia \
__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/10_nvidia.json \
./build/renderer /path/to/model.glb
```

---

## Controls

| Input | Action |
|---|---|
| `W` / `A` / `S` / `D` | Move camera horizontally |
| `Q` / `E` | Move camera down / up (`Shift` for 3x speed) |
| `R` | Reset camera to scene framing |
| Mouse | Look around |
| Scroll Wheel | Zoom (adjust FOV) |
| `1` / `2` | Switch to **Realistic PBR** / **Stylized Toon** preset |
| `Tab` | Toggle between **Realistic PBR** and **Stylized Toon** presets |
| `3` / `0` | Final composited render view |
| `4` / `Z` | Toggle wireframe rendering mode |
| `5` / `N` | Toggle normal visualization |
| `6` / `7` / `8` | Inspect **Shadow Map** / **HDR Color Buffer** / **Bloom Bright Pass** |
| `F1` / `F2` | Switch between primary demo (or imported model) and 10,000-object stress scene |
| `F3` / `F4` | Switch to **Realistic PBR Studio** / **Stylized Crystal Sanctuary** showcase scenes |
| `F12` | Save PNG screenshot |
| `P` | Print live CPU/GPU frame time, draw calls, and FPS telemetry |
| `[` / `]` | Decrease / increase HDR exposure |
| `Esc` | Quit |

---

## Project Structure

```text
.
├── CMakeLists.txt
├── assets/
│   └── shaders/
│       ├── blur.frag                    # Separable Gaussian blur for bloom
│       ├── brdf_lut.frag                # Split-sum BRDF integration LUT generator
│       ├── cubemap.vert                 # Cubemap face capture vertex shader
│       ├── depth.frag                   # Shadow map depth fragment shader
│       ├── depth.vert                   # Shadow map depth vertex shader
│       ├── env_procedural.frag          # Procedural HDR sky/studio environment
│       ├── equirect_to_cubemap.frag     # Equirectangular HDR to cubemap converter
│       ├── fullscreen.vert              # Attribute-less fullscreen triangle vertex shader
│       ├── irradiance_convolution.frag  # Diffuse IBL irradiance cubemap convolution
│       ├── outline.frag                 # Stylized outline fragment shader
│       ├── outline.vert                 # Clip-space extruded outline vertex shader
│       ├── point_depth.frag             # Omnidirectional point-light depth fragment shader
│       ├── point_depth.vert             # Omnidirectional point-light depth vertex shader
│       ├── postprocess.frag             # Bloom composite, ACES tone mapping, gamma, posterize
│       ├── prefilter_env.frag           # Specular IBL GGX importance-sampled prefilter
│       ├── scene.frag                   # Unified PBR + Toon shading, normal maps, IBL, PCF shadows
│       ├── scene.vert                   # World-space transform, TBN, light-space projection
│       ├── skybox.frag                  # HDR environment skybox fragment shader
│       ├── skybox.vert                  # HDR environment skybox vertex shader
│       ├── triangle.frag                # Initial milestone shader (legacy)
│       └── triangle.vert                # Initial milestone shader (legacy)
├── external/
│   └── glad/                            # Vendored OpenGL 3.3 Core loader
├── showcase/
│   ├── demo.mp4                         # 6-second 720p demonstration video
│   └── screenshots/                     # 1080p & 4K showcase captures
└── src/
    ├── bench_multithreading.cpp         # CPU scaling & consistency benchmark (50k objects)
    ├── main.cpp                         # Window setup, input handling, and application loop
    ├── test_renderer.cpp                # Milestone 7 validation & render-target test suite
    └── renderer/
        ├── Camera.cpp / .hpp
        ├── Frustum.hpp                  # View-frustum plane extraction & sphere culling
        ├── GLResource.hpp               # Move-only RAII OpenGL handle wrappers
        ├── Geometry.cpp / .hpp          # Procedural mesh generators (sphere, torus, crystal, etc.)
        ├── IBL.cpp / .hpp               # Procedural/HDR environment & IBL map baking
        ├── Mesh.cpp / .hpp
        ├── Model.cpp / .hpp
        ├── PointShadowMap.cpp / .hpp    # Omnidirectional point-light shadow cubemaps
        ├── PostProcessor.cpp / .hpp
        ├── RenderConfig.hpp             # Visual style presets and material parameters
        ├── Renderer.cpp / .hpp          # Render pass orchestration and shadow caching
        ├── Scene.cpp / .hpp             # Scene lights, render items, and shadow dirty state
        ├── Shader.cpp / .hpp
        ├── ShadowMap.cpp / .hpp
        └── ThreadPool.cpp / .hpp        # Reusable std::jthread worker pool
```

---

## Roadmap & Known Limitations

### Completed
- [x] **Milestone 1:** CMake setup, GLFW/GLAD initialization, basic shader & VAO/VBO pipeline
- [x] **Milestone 2:** 3D transformations, depth testing, face culling, interactive camera
- [x] **Milestone 3:** Indexed meshes, `stb_image` textures, Assimp model loading
- [x] **Milestone 4:** PBR (Cook-Torrance GGX) and stylized toon shading + stencil-masked outlines
- [x] **Milestone 5:** Shadow mapping, HDR framebuffer, bloom, ACES tone mapping, gamma correction
- [x] **Milestone 6 — CPU Multithreading:**
  - [x] Establish a single-threaded performance baseline before introducing multithreading.
  - [x] Measure frame time and CPU time at different worker counts.
  - [x] Compare single-threaded and multithreaded performance using the same scene and workload.
  - [x] Measure scaling efficiency and identify when additional threads stop helping.
  - [x] Verify that output remains consistent across different thread counts.

- [x] **Milestone 7 — Renderer Architecture and Optimization:**
  - [x] Ensure reliable resource lifetime management for textures, buffers, framebuffers, and shaders.
  - [x] Handle window resizing, including framebuffer attachments and camera projection.
  - [x] Handle missing assets and shader compilation failures gracefully.
  - [x] Make it easy to switch between the stylized and realistic scenes.
  - [x] Record CPU frame time, GPU frame time, draw calls, and frame rate.
  - [x] Validate framebuffer and render-pass configurations.
  - [x] Add a wireframe rendering mode.
  - [x] Add normal visualization.
  - [x] Add ways to inspect render targets, such as the shadow map and HDR color buffer.
  - [x] Test the renderer with a scene containing many objects.

- [x] **Milestone 8 — Final Showcase and Validation:**
  - [x] Create a polished stylized scene.
  - [x] Create a polished realistic scene.
  - [x] Demonstrate configurable visual styles using the same renderer.
  - [x] Record a short demonstration video.
  - [x] Capture screenshots at 1080p and 4K.
  - [x] Document hardware, graphics settings, and performance measurements.
  - [x] Verify that the project builds from a clean checkout.
  - [x] Document known limitations.

### Scope Guidance (Out of Scope)
- Vulkan or DirectX support
- A custom scene editor
- An entity-component system
- Deferred rendering
- A custom physics engine
- A large resource manager
- GPU compute or GPU-based multithreading

### Milestone 6 Benchmarks (CPU Multithreading)

Measured in `Release` (`-O3 -DNDEBUG`) on **Intel Xeon E3-1505M v5 @ 2.80GHz** (4 physical cores / 8 hardware threads) with **Mesa Intel HD Graphics P530 (SKL GT2)** at `1280x720`, running `./build/bench_multithreading 50000 60` (`50,000` dynamic objects, `3,897` visible after frustum culling, `60` measured frames after 5 warmup frames):

| Threads | Scene Update (ms) | Frustum Cull (ms) | Parallel CPU Work (ms) | Wall Frame (ms) | FPS | CPU Speedup | Scaling Efficiency | Output Consistency |
|---|---|---|---|---|---|---|---|---|
| 1 (baseline) | 3.720 | 1.215 | 4.935 | 11.245 | 88.9 | 1.00x | 100.0% | PASS (`pxDiff=0`) |
| 2 | 2.680 | 1.116 | 3.796 | 10.571 | 94.6 | 1.30x | 65.0% | PASS (`pxDiff=0`) |
| 4 | 1.796 | 0.998 | 2.794 | 10.603 | 94.3 | 1.77x | 44.1% | PASS (`pxDiff=0`) |
| 8 | 1.207 | 0.811 | 2.018 | 9.280 | 107.8 | 2.45x | 30.6% | PASS (`pxDiff=0`) |

- **Key Observations:** Parallelizing `Scene::update` and `Renderer::prepareCulledIndices` reduces the parallel CPU workload from **4.935 ms** (1 thread) down to **2.018 ms** (8 threads, **2.45x** speedup), lifting overall frame rate from **88.9 FPS** (`11.245 ms`) to **107.8 FPS** (`9.280 ms`). Scaling efficiency tapers from **65.0%** at 2 threads to **44.1%** at 4 physical cores and **30.6%** at 8 hardware threads due to per-frame barrier synchronization, memory-bandwidth saturation across `RenderItem` arrays, and Hyper-Threading contention. For small scenes (`< 512` items, such as the 5-cube demo), `ThreadPool::parallelFor` runs inline with zero dispatch overhead.

### Showcase & Final Validation (Milestone 8)

- **Showcase Scenes:**
  - **Realistic PBR Studio (`--scene realistic`):** Normal-mapped and metallic-roughness tiled slate courtyard, stepped plinth, brushed gold hero sphere, animated chrome torus, HDR emissive orbs with quarter-resolution bloom, 5-sphere PBR material progression arc, and architectural colonnade casting PCF directional shadows.
  - **Stylized Crystal Sanctuary (`--scene stylized --stylized`):** Floating multi-tier stone sanctuary, animated cyan crystal centerpiece, dual tilted orbital rings, floating peripheral shards, monoliths with glowing orbs, quantized cel-shading bands, stencil-masked inverted-hull outlines, and post-gamma posterization.
- **Captures & Video:**
  - **Demonstration Video (720p @ 30 FPS):** `showcase/demo.mp4` (orbiting the Realistic PBR Studio, switching live to Stylized Toon mode on the exact same scene, then orbiting the Stylized Crystal Sanctuary).
  - **1080p Captures:** `showcase/screenshots/realistic_1080p.png`, `showcase/screenshots/style_comparison_stylized_1080p.png`, `showcase/screenshots/stylized_1080p.png`.
  - **4K Captures:** `showcase/screenshots/realistic_4k.png`, `showcase/screenshots/stylized_4k.png`.
- **Hardware & Graphics Settings:**
  - **CPU:** Intel Xeon E3-1505M v5 @ 2.80 GHz (4 cores / 8 threads)
  - **GPU / Driver:** Mesa Intel HD Graphics P530 (SKL GT2), OpenGL 3.3 Core (Mesa 26.2.2); headless 1080p/4K/video captures rendered offscreen under Xvfb (`llvmpipe` LLVM 22.1.8)
  - **Settings:** 3-cascade 2048x2048 directional CSM + 512x512 point-light shadow cubemaps, `GL_RGBA16F` HDR buffer, quarter-resolution 10-pass Gaussian bloom (`Realistic`), stencil-masked clip-space outlines + 3-band cel shading + 10-level posterization (`Stylized`), back-to-front alpha-blended transparency
- **Showcase Performance Measurements:**
  - **Hardware GPU (`Mesa Intel HD Graphics P530`, `1153x1254`, 60 frames):**
    - Realistic PBR Studio: **47.36 FPS** | CPU: **1.07 ms** | GPU: **20.86 ms** | Draws: `209` (`32/36` visible)
    - Stylized Crystal Sanctuary: **83.74 FPS** | CPU: **0.93 ms** | GPU: **12.57 ms** | Draws: `174` (`25/27` visible)
  - **Clean Build Verification:** Fresh `cmake -B build_clean -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build_clean -j$(nproc)` compiled all targets cleanly under GCC 16.2.1 (`-Wall -Wextra -Wpedantic`) with zero warnings, and all 8 groups in `test_renderer` passed.

### Current Limitations
- No known limitations within the Milestones 1–8 scope (CSM directional shadows, dynamic point-light cubemap shadows, back-to-front alpha-blended transparency, full PBR texture maps, IBL, and multithreaded scene/culling updates are all implemented). Future optional extensions beyond the roadmap include skeletal animation and screen-space reflections (SSR).
