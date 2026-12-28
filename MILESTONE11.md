# Milestone 11 — cinematic environments (implementation preview)

Based on the uploaded M10.8 snapshot. Existing effects remain opt-in; `--cinematic` enables the new group, and the forest and ruins scenes enable it automatically.

## Build and run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/test_renderer
./build/renderer --scene forest --ssao --fxaa --pcss --bloom-pyramid --fov 48 --focus 22
./build/renderer --scene ruins --ssao --fxaa --pcss --bloom-pyramid --fog-density 0.028
python3 tools/scene.py run scenes/forest.json
./build/renderer --scene forest --frames 5 --screenshot forest.png
```

For live effect adjustment build with `-DRENDERER_ENABLE_UI=ON` and launch with `--ui`. The Cinematic environment tree exposes all new settings. `--focus` is a distance in scene units, `--aperture` is a blur scale (not an f-number), `--fov` is vertical degrees, and `--fog-density` is an extinction scale. Use the existing `--camera-eye` / `--camera-target` flags for framing. `--no-skybox` hides the new sky/clouds, but not fog.

## Implementation

- Sampleable HDR depth/stencil attachment, inverse view-projection reconstruction and camera/sun/cascade uniforms.
- Exponential height fog with 3D density noise, Beer–Lambert transmittance, Henyey–Greenstein phase function and directional cascade shadow sampling for light shafts.
- Analytic Rayleigh/Mie-inspired sky with sun disk, horizon extinction and sun-dependent scattering. This is an approximation, not a fully calibrated planetary atmosphere model.
- Ray-marched 3D layered clouds with animated FBM density, coverage control, extinction and approximate light self-shadowing.
- Depth-aware golden-angle gather depth of field, configurable focus and blur, camera FOV.
- Vignette, animated grain, chromatic aberration, saturation and contrast controls; existing bloom, ACES and FXAA retained.
- Seeded procedural forest and overgrown architectural ruins with trees, branches, understory, stonework and generated material maps. Forest includes a tessellated uneven terrain mesh. No third-party assets are bundled or downloaded.

## Known limitations

This version uses full-resolution post-process ray marching; it has no temporal volumetric history or half-resolution froxel grid. Atmosphere/clouds are composited onto background depth pixels, fog integrates to opaque depth, and transparent surfaces do not have their own volumetric depth. Reflections and IBL use the existing environment, not the new camera-space sky. Volumetrics do not contribute to the pre-existing bloom extraction. Cloud geometry does not cast ground shadows. DOF is a screen-space approximation, not a physical lens simulation. Procedural assets are stylized approximations and visual realism has not been validated. Grain and cloud animation use elapsed wall time. Existing screenshots are from the input project, not new renders.

## Verification

- `python3 tests/test_scene_launcher.py`: passed (4 tests).
- `python3 tests/cinematic_shader_egl.py`: passed GLSL vertex/fragment compile and program link on headless Mesa EGL.
- Forest launcher dry-run: passed.
- Added C++ renderer regression for forest and cinematic output; not executed here.
- Full CMake configuration blocked by missing GLFW development package; dependency installation failed because the package server DNS was unavailable. No native renderer build, runtime image, performance benchmark or full regression result is claimed.
