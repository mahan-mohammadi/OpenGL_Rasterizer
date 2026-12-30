# Rendering Architecture

The engine uses an explicit OpenGL 3.3 Core forward HDR pipeline written in C++20 with RAII GPU resource wrappers (`src/renderer/GLResource.hpp`).

## Frame Graph

```mermaid
flowchart TD
    A[Scene update & CPU frustum culling] --> B[3-cascade directional CSM & point-light cubemap shadows]
    B --> C[Optional SSAO & bilateral blur]
    C --> D[Cached reflection probes & planar mirror capture]
    D --> E[Forward opaque HDR + bright-buffer shading]
    E --> F[WorldShowcase pass: clipmap terrain, interior-mapped city, foliage, ocean, volumetric smoke/particles]
    F --> G[Rayleigh/Mie skybox & raymarched volumetric clouds]
    G --> H[Optional SSR / Hi-Z temporal SSR & transmission]
    H --> I[Transparent forward pass]
    I --> J[Bloom: Gaussian or multiscale pyramid]
    J --> K[Post-FX: god rays, anamorphic lens flare, motion bloom]
    K --> L[Color grading, ACES/AgX tone mapping, sRGB encode]
    L --> M[Optional FXAA -> swapchain]
```

## Directory Layout

- `src/renderer/` — Core renderer, shaders (`#include` preprocessing + hot-reload), camera, frustum culling, IBL, CSM, SSAO, SSR, PostProcessor, thread pool, GPU profiler.
- `src/world/` — `WorldShowcase`: ridged fractal terrain + hydraulic erosion, geometry clipmaps, procedural city, instanced foliage, ocean wave spectrum, and smoke/particle simulation.
- `src/game/` — First-person survival game milestone: `PlayerController`, `CollisionWorld`, `Terrain`.
- `src/ui/` — Optional Dear ImGui scene editor (`-DRENDERER_ENABLE_UI=ON`).
- `assets/shaders/` — GLSL 330 core vertex/fragment shaders and shared modules in `assets/shaders/include/`.
- `showcase/screenshots/` — Native renderer captures (zero AI imagery or external rendering).
- `tests/` & `src/test_*.cpp` — Unit, gameplay, and headless Mesa regression tests.

## Shader Include System

`Shader` (`src/renderer/Shader.*`) resolves `#include "include/..."` directives recursively with `#pragma once` tracking and file modification-time monitoring for hot-reload.

Shared GLSL modules:
- `include/noise.glsl` — hash, value noise, FBM, ridged FBM, Worley
- `include/atmosphere.glsl` — Rayleigh + Henyey–Greenstein Mie scattering, aerial perspective, cloud slab density
- `include/pbr.glsl` — Cook–Torrance GGX helpers
- `include/shadows.glsl` — shadow sampling helpers
- `include/toon.glsl` — stylized cel shading helpers

## Headless Testing

On Linux without a physical display, both automated tests and screenshot captures run under `xvfb-run`:

```bash
./build/test_gameplay
xvfb-run -a -s "-screen 0 1280x720x24" ./build/test_renderer
```
