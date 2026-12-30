# Feature Matrix

Every rendering, procedural-generation, simulation, and gameplay system implemented in this repository, along with its primary source files and CLI controls.

## Procedural World & Terrain

| Feature | Implementation | Source Files |
| --- | --- | --- |
| **Ridged Fractal Terrain** | Multi-octave domain-warped FBM + ridged multifractal elevation synthesis with island masking and harbor plateau flattening | `src/world/WorldShowcase.cpp`, `assets/shaders/include/noise.glsl` |
| **Hydraulic Erosion** | 55,000-droplet particle-based erosion simulation (inertia, gravity, sediment capacity, evaporation, 3×3 weighted brush) generating height + flow/deposition erosion maps | `src/world/WorldShowcase.cpp` |
| **Geometry Clipmaps** | 4 nested camera-centered concentric LOD ring meshes with vertex-shader grid snapping and optional `--clipmap-lod` visualization | `src/world/WorldShowcase.cpp`, `assets/shaders/terrain_clipmap.vert` |
| **Texture Splatting** | Elevation, slope, and hydraulic-erosion-mask blending across sand, grass, moss, rock, deposited sediment, wet shoreline, and alpine snow with procedural micro-detail normals and roughness | `assets/shaders/terrain_clipmap.frag` |
| **Procedural Noise** | Shared GLSL noise library: hash, 2D/3D value noise, FBM, ridged FBM, Worley | `assets/shaders/include/noise.glsl` |

## Water, Atmosphere & Volumetrics

| Feature | Implementation | Source Files |
| --- | --- | --- |
| **Ocean Wave Spectrum** | 8-wave directional Gerstner wave superposition with analytic normals, Jacobian crest foam, Beer–Lambert shallow/deep absorption, Fresnel sky reflection, subsurface wave translucency, and GGX sun glitter | `assets/shaders/ocean.vert`, `assets/shaders/ocean.frag` |
| **Rayleigh & Mie Scattering** | Analytic physically inspired atmospheric sky radiance, sunset ozone band, sun disk/aureole, and distance-based aerial perspective | `assets/shaders/include/atmosphere.glsl`, `assets/shaders/skybox.frag` |
| **Volumetric Clouds** | Raymarched cloud slab with FBM density erosion, Henyey–Greenstein phase function, Beer–Lambert self-shadowing, powder effect, and horizon fade | `assets/shaders/skybox.frag`, `assets/shaders/include/atmosphere.glsl` |
| **Volumetric Smoke** | Camera-facing soft billboard smoke plumes rising from procedural city rooftops with FBM erosion and directional sun lighting | `assets/shaders/smoke_particle.vert`, `assets/shaders/smoke_particle.frag`, `src/world/WorldShowcase.cpp` |
| **Particle Simulation** | CPU-simulated rising smoke puffs and sunlit drifting dust/spark/spray particles with lifetime recycling and instanced dynamic VBO upload | `src/world/WorldShowcase.cpp`, `assets/shaders/smoke_particle.vert` |

## City, Foliage & Geometry

| Feature | Implementation | Source Files |
| --- | --- | --- |
| **Procedural City** | Coastal skyline generator producing varied skyscrapers, stepped penthouses, and rooftop smoke emitters | `src/world/WorldShowcase.cpp` |
| **Interior Mapping** | Tangent-space ray–box intersection inside procedural window grids rendering 3D room depth, walls, floors, ceilings, Venetian blinds, seeded warm/cool lights, and Fresnel glass reflection | `assets/shaders/building_interior.vert`, `assets/shaders/building_interior.frag` |
| **Procedural Foliage** | 900 instanced multi-tier pine trees and 2,400 crossed grass tufts placed by height, slope, and city exclusion mask with wind sway | `src/world/WorldShowcase.cpp`, `assets/shaders/foliage.vert` |
| **Subsurface Scattering** | Wrapped diffuse + view-dependent back-scattered translucency for backlit foliage and ocean wave crests | `assets/shaders/foliage.frag`, `assets/shaders/ocean.frag` |
| **Instancing & Many Meshes** | Hardware instancing across world showcase (`WorldShowcase`) plus 10,000-object frustum-culled benchmark scene (`--scene stress`) | `src/renderer/Mesh.cpp`, `src/renderer/Scene.cpp`, `src/world/WorldShowcase.cpp` |

## Materials, Lighting & Reflections

| Feature | Implementation | Source Files |
| --- | --- | --- |
| **PBR Materials** | Cook–Torrance GGX metallic/roughness workflow with clearcoat, anisotropy, Charlie sheen, iridescence, and screen-space transmission (Beer–Lambert absorption & RGB dispersion) | `assets/shaders/scene.frag`, `assets/shaders/include/pbr.glsl` |
| **Normal, Roughness & AO Maps** | Tangent-space normal mapping, metallic/roughness textures, material AO maps, and emissive maps/factors | `assets/shaders/scene.frag`, `src/renderer/Model.cpp` |
| **Emissive Materials** | HDR emission feeding bloom extraction and bright-buffer post-processing | `assets/shaders/scene.frag`, `src/renderer/PostProcessor.cpp` |
| **Image-Based Lighting (IBL)** | Split-sum diffuse irradiance cubemap, mip-prefiltered specular cubemap, and BRDF LUT from Radiance HDR / OpenEXR or procedural sky | `src/renderer/IBL.cpp`, `assets/shaders/env_procedural.frag` |
| **Cascaded Shadow Maps (CSM)** | 3-cascade directional shadow maps with PCF/PCSS and cached point-light cubemap shadows | `src/renderer/ShadowMap.cpp`, `src/renderer/PointShadowMap.cpp`, `assets/shaders/include/shadows.glsl` |
| **Screen-Space Ambient Occlusion** | Scalable SSAO with bilateral blur and viewport inspection (`--inspect ao`) | `src/renderer/SSAO.cpp`, `assets/shaders/ssao.frag` |
| **Planar Reflections** | Mirrored-camera planar reflection captures on marked floor receivers | `src/renderer/Renderer.cpp`, `assets/shaders/scene.frag` |
| **Screen-Space Reflections (SSR)** | Legacy SSR, half-resolution Hi-Z SSR, and temporal stabilization | `src/renderer/ScreenReflections.cpp`, `assets/shaders/ssr_*.frag` |
| **Contact Shadows & Parallax** | Configurable contact-shadow parameters in `RenderConfig` and tangent-space parallax depth effects in facade interior mapping | `src/renderer/RenderConfig.hpp`, `assets/shaders/building_interior.frag` |

## Cinematic Post-Processing

| Feature | Implementation | Source Files |
| --- | --- | --- |
| **HDR Bloom** | Selectable 10-pass Gaussian blur or multiscale downsample/upsample bloom pyramid (`--bloom-pyramid`) | `src/renderer/PostProcessor.cpp`, `assets/shaders/blur.frag` |
| **Crepuscular God Rays** | Depth-masked radial sun-shaft scattering pass (`post_fx.frag` mode 0, `--god-rays`) | `assets/shaders/post_fx.frag`, `src/renderer/PostProcessor.cpp` |
| **Anamorphic Lens Flare** | Wide horizontal cyan-tinted Gaussian bright-pass streak (`post_fx.frag` mode 1, `--anamorphic`) | `assets/shaders/post_fx.frag`, `src/renderer/PostProcessor.cpp` |
| **Motion Bloom** | Camera-velocity-aligned directional HDR smear (`post_fx.frag` mode 2, `--motion-bloom`) | `assets/shaders/post_fx.frag`, `src/renderer/PostProcessor.cpp` |
| **Tone Mapping & Color Grading** | ACES & AgX (`--agx`) tone mapping, color temperature, contrast, saturation, vignette, and presets (`neutral`, `teal-orange`, `moody`, `golden`) | `assets/shaders/postprocess.frag`, `src/renderer/PostProcessor.cpp` |
| **Anti-Aliasing** | Optional screen-space FXAA pass (`--fxaa`) | `assets/shaders/fxaa.frag`, `src/renderer/PostProcessor.cpp` |

## Gameplay & Verification

- **Playable First-Person Controller** (`src/game/PlayerController.*`, `src/game/CollisionWorld.*`, `src/game/Terrain.*`) with WASD movement, diagonal normalization, jumping, jump buffering, slope traversal, AABB/cylinder sliding, overhead ceiling collision, and world boundary clamping.
- **Automated Tests**: `test_gameplay` (14/14 passing) and `test_renderer` (8/8 passing).
