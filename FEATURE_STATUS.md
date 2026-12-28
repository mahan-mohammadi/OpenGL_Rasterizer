# Rendering and world-feature status

This file distinguishes existing renderer features, new working foundations, and work that still requires a production implementation. A shader or CPU utility is not automatically a complete game-ready system.

## Existing integrated renderer features

- PBR metallic/roughness shading, clearcoat, sheen, anisotropy, iridescence, emissive materials, transmission/refraction approximation.
- Tangent-space normal mapping, sRGB albedo/emissive texture sampling, metallic/roughness and AO maps.
- Image-based lighting, screen-space reflections (including Hi-Z path), local reflection probes, planar reflections.
- Cascaded shadow maps, point-light cubemap shadows, PCSS, SSAO, HDR rendering, bloom, ACES tone mapping, FXAA, and color grading via tone mapping.

## Added in this revision

- OpenGL 4.3 Core is now the enforced context baseline; startup reports the driver, GL/GLSL versions and compute workgroup limit, and exits with a clear error if the driver cannot provide 4.3.
- Hardware-conscious quality selection defaults to `--quality low`; medium/high/ultra remain opt-in. The default worker-pool size is capped at six logical threads to leave CPU headroom for the driver and foreground work.

- Deterministic ridged-fractal heightfield generation.
- CPU droplet-based hydraulic erosion.
- CPU nested geometry-clipmap ring/index generation.
- Deterministic procedural foliage placement and city block/building placement.
- A procedural `--scene world` showcase combining eroded terrain, buildings, and trees.
- Gerstner-wave ocean displacement and normal evaluation (CPU simulation utility).
- Bounded CPU particle simulation with lifetime and capacity management.
- Parallax occlusion-style UV displacement for imported height/displacement textures.
- Terrain texture splatting, procedural roughness variation, procedural interior-room shading, and wrap-light subsurface approximation.
- Improved cotangent-frame normal-map fallback for meshes without tangents.
- Rayleigh/Mie-inspired procedural sky, static procedural cloud coverage, sun aureole and approximate crepuscular shafts.
- Anamorphic-style horizontal bloom streak.
- Corrected imported material ownership, texture color-space handling, and transmission opacity.

## Not yet production/game-ready

The OpenGL 4.3 change is an API/platform foundation, not a claim that all advanced systems below are complete. The next implementation milestone must integrate and validate the compute and render passes end-to-end, with measured results on the Intel HD Graphics P530 baseline.

- Geometry clipmaps are generated as CPU ring data but are not yet camera-following, streamed, stitched, or GPU-updated.
- Ocean support is a Gerstner-wave utility, not an FFT/Tessendorf wave spectrum or integrated water render pass.
- Particle simulation is CPU-side and not yet a GPU billboard/volumetric smoke renderer.
- Clouds and crepuscular shafts are static cubemap approximations, not temporally marched volumetric raymarching with temporal reprojection.
- Subsurface scattering and interior mapping are inexpensive material approximations, not physically based diffusion or full view-dependent room-box intersection.
- Contact-hardening shadows exist through PCSS, but a separate screen-space contact-shadow pass is not implemented.
- Motion blur is not implemented.
- Anamorphic bloom is a low-cost post-process streak, not a full lens simulation.
- No shipped game content, gameplay loop, collision/physics, asset streaming, save system, or platform certification is included.

The repository is a rendering-engine project and a feature-rich prototype. It should not be advertised as a finished game-ready renderer until the remaining items above are implemented and validated on target hardware.

## OpenGL 4.3 advanced GPU systems (work in progress)

The current branch adds an `AdvancedSystems` OpenGL 4.3 compute subsystem and wires it into the HDR scene pass. It currently provides:

- Camera-following, five-level geometry clipmap generation into an SSBO and procedural-world terrain draw.
- Phillips-spectrum ocean wave evolution with separable 2D inverse FFT at quality-scaled resolutions (128/256/512), rendered as a water surface in the procedural-world scene.
- Compute-shader volumetric cloud and procedural smoke raymarch buffers, composited into the HDR scene.
- A dedicated depth-buffer-driven screen-space contact-shadow compute pass.
- Camera-reprojection motion blur using current inverse view-projection and previous view-projection matrices.
- Material-mask-driven, depth-aware screen-space subsurface diffusion. The scene bright target alpha channel carries the per-pixel subsurface mask while its RGB channels remain the bloom source.
- GPU SSBO particle integration and depth-tested point-sprite rendering.
- An asynchronous GPU timestamp stage for the advanced pass, plus `--benchmark-advanced` for a fixed-camera 240-frame procedural-world run.

**Remaining quality gaps before calling these production/game-ready:** cloud and smoke raymarching are not yet clipped against scene depth or shadowed by the scene's light/shadow system. Contact shadows use depth comparisons rather than a robust depth-and-normal horizon search. Motion blur currently handles camera motion but not per-object velocity buffers. SSS is a material-masked, depth-aware diffusion approximation; it does not yet implement a calibrated multi-lobe profile or thickness-aware transmission. The benchmark mode provides repeatable frame and pass timing, but its measurements still need to be collected on target hardware and used to tune defaults. Treat these as implemented foundations with explicit limitations, not as a claim of parity with a mature commercial renderer.
