# OpenGL Real-Time Renderer

A C++20 real-time 3D rasterization renderer built from the ground up on Linux using OpenGL 3.3 Core. The renderer supports both **physically based realistic rendering** and **stylized toon rendering** through a single unified, configuration-driven pipeline rather than separate rendering engines.

---

## Features

- **Core Graphics Pipeline (OpenGL 3.3 Core):** Custom shader compilation/linking, VAO/VBO/EBO mesh abstraction, depth testing, and face culling.
- **Interactive 3D Camera:** Free-fly camera with keyboard movement, mouse look, and scroll-wheel FOV zoom.
- **Asset Loading:** Multi-mesh 3D model importing (`.glb`, `.gltf`, `.obj`, etc.) via Assimp with texture and embedded image loading via `stb_image`.
- **Dual Visual Styles (`RenderConfig`):**
  - **Realistic Mode (PBR):** Cook-Torrance GGX metallic-roughness shading, directional and point lighting, HDR rendering (`GL_R11F_G11F_B10F`), quarter-resolution ping-pong Gaussian bloom, ACES filmic tone mapping, and sRGB gamma correction.
  - **Stylized Mode (Toon):** Quantized cel-shading bands, rim lighting, stencil-masked clip-space inverted-hull outlines, and configurable post-gamma posterization.
- **Shadow Mapping:** Orthographic directional shadow pass with 3x3 Percentage-Closer Filtering (PCF).
- **HDR Post-Processing Pipeline:** Multi-target HDR framebuffer (`COLOR_ATTACHMENT0` scene + `COLOR_ATTACHMENT1` bright pass) with `GL_DEPTH24_STENCIL8` attachment and automatic window resize handling.

---

## Rendering Pipeline

Both realistic and stylized scenes execute through the same five-stage forward pipeline:

1. **Shadow Pass:** Renders scene depth from the directional light's perspective into `ShadowMap` (`depth.vert` / `depth.frag`).
2. **HDR Geometry Pass:** Renders the scene into a floating-point framebuffer (`scene.vert` / `scene.frag`), outputting shaded HDR color and extracting pixels above `bloomThreshold`. When outlines are enabled, this pass also writes a mask to the stencil buffer.
3. **Outline Pass *(Stylized mode)*:** Renders front-culled, clip-space extruded geometry (`outline.vert` / `outline.frag`) masked against the stencil buffer so outlines never overwrite mesh interiors.
4. **Bloom Pass *(Realistic mode)*:** Applies a separable two-pass Gaussian blur (`fullscreen.vert` / `blur.frag`) at quarter resolution using ping-pong framebuffers.
5. **Post-Processing Pass:** Draws a fullscreen triangle (`fullscreen.vert` / `postprocess.frag`) to the default framebuffer, combining bloom, exposure, ACES tone mapping, sRGB gamma correction, and optional posterization.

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
| `W` / `A` / `S` / `D` | Move camera |
| Mouse | Look around |
| Scroll Wheel | Zoom (adjust FOV) |
| `1` | Switch to **Realistic PBR** preset (PBR + HDR Bloom) |
| `2` | Switch to **Stylized Toon** preset (Cel Shading + Outlines + Posterization) |
| `[` / `]` | Decrease / increase HDR exposure |
| `Esc` | Quit |

---

## Project Structure

```text
.
├── CMakeLists.txt
├── assets/
│   └── shaders/
│       ├── blur.frag          # Separable Gaussian blur for bloom
│       ├── depth.frag         # Shadow map depth fragment shader
│       ├── depth.vert         # Shadow map depth vertex shader
│       ├── fullscreen.vert    # Attribute-less fullscreen triangle vertex shader
│       ├── outline.frag       # Stylized outline fragment shader
│       ├── outline.vert       # Clip-space extruded outline vertex shader
│       ├── postprocess.frag   # Bloom composite, ACES tone mapping, gamma, posterize
│       ├── scene.frag         # Unified PBR + Toon shading, PCF shadows, bright-pass
│       ├── scene.vert         # World-space transform & light-space projection
│       ├── triangle.frag      # Initial milestone shader (legacy)
│       └── triangle.vert      # Initial milestone shader (legacy)
├── external/
│   └── glad/                  # Vendored OpenGL 3.3 Core loader
└── src/
    ├── main.cpp               # Window setup, input handling, and render loop
    └── renderer/
        ├── Camera.cpp / .hpp
        ├── Mesh.cpp / .hpp
        ├── Model.cpp / .hpp
        ├── PostProcessor.cpp / .hpp
        ├── RenderConfig.hpp   # Visual style presets and material parameters
        ├── Shader.cpp / .hpp
        └── ShadowMap.cpp / .hpp
```

---

## Roadmap & Known Limitations

### Completed
- [x] **Milestone 1:** CMake setup, GLFW/GLAD initialization, basic shader & VAO/VBO pipeline
- [x] **Milestone 2:** 3D transformations, depth testing, face culling, interactive camera
- [x] **Milestone 3:** Indexed meshes, `stb_image` textures, Assimp model loading
- [x] **Milestone 4:** PBR (Cook-Torrance GGX) and stylized toon shading + stencil-masked outlines
- [x] **Milestone 5:** Shadow mapping, HDR framebuffer, bloom, ACES tone mapping, gamma correction

### Planned
- [ ] **Milestone 6:** CPU multithreading (`std::jthread` thread pool for scene updates, frustum culling, and render-item preparation with profiling benchmarks)
- [ ] **Milestone 7:** Decoupled `Scene` / `Renderer` / `RenderPass` architecture, frustum culling, normal mapping, and RenderDoc/GPU profiling

### Current Limitations
- Render orchestration and scene setup currently live in `src/main.cpp`.
- Directional shadow map is re-rendered every frame even for static imported models.
- Normal mapping and image-based lighting (IBL) are not yet implemented; ambient lighting uses a constant approximation.
