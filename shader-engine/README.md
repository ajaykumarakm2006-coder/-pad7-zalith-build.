# PrismaNative M7 Integrated Mobile — v1.0.0 alpha

## Integrated2 continuation (2026-11-02)

Corrects the renderer-specific zero-to-one depth convention and top-origin
screenquad UVs, keeps distant geometry in depth effects, uses Minecraft's
interpolated sun-disc angle and current FOV, rotates held lights with the camera,
and resets cached local lights when changing worlds. Daylight grading no longer
depends on whether the sun is in view. Underwater scattering is bounded by scene
brightness and artificial fixed-sun water glints are removed. Light scans avoid
unloaded chunks and retain double precision until making camera-relative offsets.

Build evidence: ARM64 Gradle assemble/remap completed with dependency verification
enabled; 20 targeted host JUnit/native-shaderc tests, 12 Python pack tests, loader
checks and independent spirv-val validation of 39 modules passed. The full Gradle
test task and Android rendered-pixel/FPS acceptance have not been completed.
The renderer's bytecode and remapped screenquad were inspected on the Pad7.
No gameplay or world files were changed. Test this candidate in a separate profile.

Moving shadow maps, geometry reflections/refraction, shadowed dynamic lights and
proper occluded volumetric cloud lighting remain unfinished. This is a combined
development candidate, not completion of the full M7 renderer specification.

**One integrated installation:** Minecraft Java 1.21.11 Fabric + one
previously certified VulkanMod JAR + one PrismaNative M7 engine JAR +
one `PrismaNative-Integrated-M7.zip` in `shaderpacks`. Select M7 in the
PrismaNative menu, exit completely, then restart so cloud and terrain
material meshes are rebuilt. Keep M6 in another instance as rollback.

## Implemented in this integrated developer build

- **Night lighting:** removes M6's fixed-direction terrain brightness
  bonus. Keeps Minecraft/VulkanMod's vanilla lightmap responsible for
  block lighting, night vision, and sky-darkening. Minecraft settings
  such as Gamma or other fullbright mods can still defeat darkness.
  A CPU world-clock/wetness sun factor drives M7's post warmth and shafts.
- **Water/ice:** chunk builder tags water covered by ice, glass or solid
  overhead with material 4, so it does not receive a fabricated sky
  reflection. Uncovered upper surface only gets bounded sky Fresnel and
  two light waves. Preserves atlas UV, alpha, actual liquid movement and
  game rules. **True object reflections and refraction not implemented.**
- **Underwater:** actual camera-fluid state selects depth-aware aqua
  absorption and modest screen-space caustics in the same post renderer.
- **Sun rays:** screen-projected day/night sun with CPU camera transform;
  a reduced-resolution pass samples Minecraft's depth buffer to create
  sky-occluded radial shafts. This is an approximation of volumetrics,
  not raymarched fog. Uses the certified renderer's Vulkan zero-to-one depth
  and top-origin texture UVs; rendered-pixel validation is still required.
- **Nearby lights:** on the client/render thread, scans up to 1,521
  nearby block states every ~30 frames, keeping up to 4 closest luminous
  sources and optionally held light-emitting block items. Depth-based
  screen-space falloff adds a local warm glow. This is a **screen-space
  approximation without shadow visibility tests**, not a complete
  physically accurate dynamic point-light system. No world lightmap
  alterations or server changes.
- **Clouds:** CPU atlas edge-alpha softening on resource reload,
  reduced internal cloud side walls, native vertex top displacement
  and inexpensive warm/cool shading. **Not true volumetric clouds.**
- **Bloom:** shares the M7 scene composite, with low-resolution blur
  targets and per-frame CPU scene uniforms. Balanced/Lite switches by
  CPU frame pacing; the HUD is rendered later and stays sharp.
- **Debug:** scene uniform uploads, light-scan counters, post CPU
  submission timing, selected tier in the environment report.
  CPU submit time is **not GPU rendering time**.

## Per-effect controls — no separate build necessary

Create `config/prismanative/m7-effects.properties`:

```properties
bloom=true
sunRays=true
underwater=true
localLights=true
clouds=true
intensity=0.68
```

All values are optional; restart for configuration updates. Cloud
preprocessing is selected at game startup; it cannot be safely changed
for already-built chunks without a resource reload/restart.

## Safety and known limitations

M7 post uniform buffers are modified only via the same GPU command
encoder used by Minecraft, on the renderer thread, after adding
COPY_DST usage to M7-owned custom uniform buffers. VulkanMod's driver
must support reading depth in the post graph. Any exception disables
the M7 post for the session, retaining the normal world render.
An interrupted activation leaves
`config/prismanative/m7-activation.pending` and starts next time in
safe mode. Delete that exact marker only if you intentionally want
another test after inspecting a crash log.

No controls, gameplay logic, physics, UI or world data are modified.
A proper terrain shadow-depth pass with a moving sun, shadowed dynamic
lights, screen-space reflections of scene geometry, and deep underwater
refraction are **not implemented in this first M7 integrated branch**.
Do not claim those effects as delivered.

## Acceptance test — one tablet test cycle

Run daylight/sunset/night at the same camera location as M6, view
a torch in a cave, inspect an ice-covered lake, dive underwater and
watch the sky near sunrise. Save `latest.log`, the report under
`config/prismanative/environment-report.json`, a screen recording
and comparable GPU frame-time data. CI compilation/spirv-val cannot
validate the actual Adreno image or GPU efficiency.

---

# PrismaNative M6 — Efficient Atmosphere (Android 1.21.11)

This is a **real implementation branch**, not a design proposal.
Use **one approved VulkanMod JAR**, one M6 engine JAR and
`PrismaNative-EfficientAtmosphere-M6.zip` in a separate Zalith profile.

## New work compared with M5

- CPU cloud-grid preprocessing during resource reload: deterministic cell
  shading and small-corner erosion, with cloud walls emitted only along
  occupied-to-empty boundaries. Prevents redundant mesh walls between
  adjacent occupied cells whose pixel RGB differs. New native cloud shader
  adds warmer top light and cooler undersides with no textures or draw passes.
- Water now **shares one derivative-based geometric normal** with daylight
  instead of calculating a second one. Replaces three time-varying wave
  terms with two, approximates Fresnel through multiplication and keeps
  vanilla alpha, atlas UVs, weather tint and liquid gameplay intact.
- M6 bloom has **four passes rather than five**. Balanced glow buffers
  are 640×428; Lite uses 448×300 (M5 was 800×534). A single 9-tap
  2D blur replaces two 9-tap separable blur passes. Base scene is kept
  full-resolution and UI remains outside post-processing.
- M6 frame-pacing policy switches Balanced → Lite after 24 sustained
  slow frames and Lite → Balanced after 180 sustained faster frames.
  It is a **CPU frame-interval heuristic**, not GPU utilization tracking.
  Default frame budget is 16.67ms. The settings file can override it.
- Separate bloom crash-recovery marker to avoid M5 and M6 conflicts.
  No gameplay/UI controls changed.
- The existing M5 concurrent shaderc terrain/cloud workers are retained.
  They do not cause 8 cores to run continuously or guarantee more FPS.

Optional file: `config/prismanative/m6-performance.properties`

```properties
bloom=adaptive
frameBudgetMs=16.67
```

Bloom options: adaptive, balanced, lite, off. Config is read at the
first bloom frame after launching Minecraft, not polled every frame.
Default is adaptive if the file is absent or invalid.

**Cloud CPU preprocessing requires the exact M6 shaderpack filename in
the selected profile at startup**, because VulkanMod constructs its
CloudGrid before the native graphics pipelines are enabled. Relaunch
Minecraft after selecting M6. Existing M5 shaders continue to work
without this opt-in processing.

### Limits and verification

Clouds remain shaded existing Minecraft cloud geometry, **not** true
volumetric raymarched clouds. Water has sky-tinted specular approximation,
not actual reflected terrain/structures or refraction. Contact shadows
remain M4 fixed-direction one-block-ish shading; **no moving shadow map**
or dynamic emissive light propagation yet. No real Android GPU benchmarks
are available from GitHub CI.

CPU submission time for bloom is logged in
`config/prismanative/environment-report.json` periodically. That
number may include driver synchronization and does **not** measure GPU
time. Compare M5 versus M6 in the same world/view/resolution with
GPU frametimes, thermal state, FPS and screenshots before concluding
that M6 saves GPU resources.

---

# PrismaNative 0.8.0-alpha / Pad7 M5 Multicore + Bloom

**New native mod build. It does not replace or modify any prior engine or VulkanMod JAR.**
M5 is a *renderer development candidate*, not a complete PC-quality shader engine.

### CPU multicore changes

- Shader ZIP verification, include resolution, shaderc GLSL->SPIR-V compilation,
  ABI reflection and disk SPIR-V caching now run in a **bounded daemon worker pool**,
  outside Minecraft's render thread. Vulkan graphics pipeline construction and
  all draws remain on the Vulkan renderer thread.
- The pool adapts to available logical CPUs (1..4 workers, reserving two CPUs
  where possible), queues at most 8 independent jobs and rejects overload
  rather than blocking the render thread. Android does the actual core scheduling;
  no unsafe CPU affinity or frequency forcing.
- Switching packs while an earlier request is queued preserves the latest
  selection. The old active pipeline stays live until an entire candidate
  compiles, creates GPU handles and passes the preflight check.
- Diagnostics record worker count, queue depth, submitted, completed, failed
  and rejected jobs in `config/prismanative/environment-report.json`.
- **Not yet parallelized:** live chunk geometry, block light flood fill or
  client-world state reads. Those are owned by Minecraft/VulkanMod/C2ME
  and should not be accessed from arbitrary worker threads.

### GPU post chain: optional mobile bloom

- The M5 native shader pack opts into `prismanative:mobile_bloom`.
- Minecraft's supported PostChain creates separate 800x534 glow targets,
  runs a luminance-extraction pass, two separable Gaussian blur passes,
  composites the glow onto a *full resolution* scene, then blits to the main
  color target. It runs **after world rendering and before the HUD**.
- The main block texture image and touch controls are not blurred or altered.
  This creates a brightness-based halo, **not** dynamic block/torch light
  propagation or ray-traced glow, and costs additional GPU render passes.
- Exception fallback disables bloom for that session. A pending marker at
  `config/prismanative/bloom-activation.pending` disables bloom on the next
  launch if a crash interrupts early post-processing. Normal renderer shutdown
  and 120 completed bloom frames clear the marker. For an intentional retry,
  delete this marker only after keeping the crash logs.

### M5 shader pack

`PrismaNative-MobileRenderGraph-M5.zip` retains the M4 sky-disc color shader,
nearby fixed-direction contact shading, native clouds and tagged water/lava/
emissive block material paths. Water receives larger visible ripple and
Fresnel-tint changes without disturbing atlas UV sampling or fluid gameplay.
Selecting the pack requires a **Minecraft restart** to install the M4 sky
source shader. Bloom is enabled when the M5 terrain pipeline becomes active.

### STILL NOT IMPLEMENTED

A real moving-sun GPU shadow map (light-space depth/caster pass and
receiver sampling), depth-correct scene water reflections/refraction, true
dynamic lighting from moving lamps/torches, and full fluid simulation.
Existing M4 contact occlusion is fixed-direction CPU chunk-build sampling.
Please do not describe the new bloom as completion of all these systems.

### Separate Pad7 test steps

Minecraft Java 1.21.11 Fabric; ONE VulkanMod binary (previously confirmed
SurfaceRecovery variant strongly preferred) and ONE PrismaNative M5 JAR in a
separate test profile. Copy M5 native ZIP to `shaderpacks` unextracted.
Enable it in Options > PrismaNative > Apply, exit and relaunch for the sky
shader, enter a world. Test torch in a cave (bright-pixel bloom), water
beside glass (ripple only water), sky gradients, nearby contact shadows.
Check `latest.log` and `environment-report.json` for shader activation and
CPU worker metrics. GPU frame-time measurements and screenshots are required
before claiming FPS or image quality; automated build tests alone are not
a device-level result.

---

# PrismaNative 0.7.0-alpha — M4 sky and local block-occlusion shadows

This **experimental build** adds a real Minecraft sky-disc shader variant and
a short-range block-occlusion visibility channel for terrain. It is *not* the
finished dynamic sun shadow-map renderer.

### Engine changes, not just presets
- SkySourceMixin intercepts exactly `core/sky` during VulkanMod's SPIR-V
  compilation. It keeps Minecraft's vertex format, normal projection,
  original fog calculation, render pass and blending, but adds direction
  interpolation and pack-provided atmospheric color grading from
  `shaders/basic/sky/atmosphere.glsl`. Original GPU shader source remains
  untouched if the pack is disabled, invalid or the renderer hash is unknown.
  Since the stock sky pipeline is cached, a **Minecraft restart after
  selecting the M4 pack** is required for this sky shader to take effect.
  Before sky compilation, M4 writes
  `config/prismanative/sky-compile.pending` and clears it only after
  successful sky pipeline compilation. If the game crashes before that,
  the marker disables the sky override on the next launch. Once the root
  cause is fixed, delete this marker to intentionally retry. No automatic
  crash loop. This does not guarantee recovery from unrelated VulkanMod
  swapchain crashes.
- ContactShadowSampler samples up to six opaque blocks toward a fixed sun
  direction **when terrain chunks are rebuilt**, gated behind the opt-in
  `prisma/contact_shadow.glsl` include. It encodes 4-bit visibility into
  previously-unused bits 16..19 of the vanilla packed light integer, which
  compress to bits 8..11 of the 16-bit vertex payload. **No vertex-stride
  change** and no change to either 4-bit Minecraft light coordinate.
- The M4 terrain shader reads that visibility value, darkening skylit surfaces
  behind nearby blocks. This can make local overhangs cast darker areas, but
  the direction is static until future development: **not moving shadows,
  no shadow map, no shadow atlas and no offscreen caster pass**. Chunk
  rebuilds are required to refresh the effect; do not call it true dynamic
  shadow mapping.
- Retains M3 water ripples, lava/emissive shading and M2 cloud shaders,
  without changing Minecraft fluid gameplay or render resolution.

### Still required for the original vision
GPU light-space depth pass + persistent texture/descriptors, caster geometry
and sun/view matrices for time-dependent distant shadows; sky exposure and
weather calibration; depth-refraction and genuine scene water reflection;
actual GPU tests on the Pad7. None is claimed implemented by this branch.

The sky-gradient source must be compiled in VulkanMod at startup, so apply
the M4 pack, exit Minecraft and relaunch to test it. Use a separate Fabric
1.21.11 profile and preserve all existing renderer/engine JARs.

---

# PrismaNative 0.6.0-alpha — Tagged water, lava and emissive materials

This is a **distinct experimental engine build**, based on M2's native
terrain+cloud architecture and exact SurfaceRecovery JAR certification.

## Added

- `FluidMaterialMixin`: tags each fluid quad as WATER, LAVA or NONE using
  the actual FluidState and FluidTags. It does not apply water effects to glass.
- `BlockMaterialMixin`: tags luminous block-model faces with EMISSIVE from
  BlockState.getLightEmission(). No world/gameplay modification.
- `TerrainMaterialBits`: packs IDs in the **4 unused low bits** of the
  compressed vertex's existing light value. Terrain remains 16 bytes/vertex;
  the two 4-bit lightmap coordinates are invariant, and stock VulkanMod shaders
  ignore the material marker.
- New original `PrismaNative-MaterialWater-M3.zip`: analytically animated water
  surface ripples and glints, water Fresnel shading, bright lava and emissive
  block-face grading. Preserves normal texture sampling, block alpha, chunk
  fade, texture detail and Minecraft's actual fluid movement.
- Independent JUnit coverage tests every possible vanilla lightmap index,
  pack presence and Mixin targets; GLSL shaderc and SPIR-V validation included.

## Still missing / not claiming completed

**Real cast shadows**, new sun-view depth render passes, camera-independent
water reflections/refraction, a dedicated sky background render pass, and
physical fluid simulation remain unimplemented. A water ripple effect is not
fluid physics. Block emission affects its rendered surface only, not nearby
illumination. These require dedicated native Vulkan resources, pass scheduling,
and safe lifetime management. The current code does NOT implement those effects.

## Compatibility and test

Do not replace any working VulkanMod JAR or install duplicate shader-engine JARs.
Use one supported VulkanMod Android or certified Pad7 SurfaceRecovery renderer
and one M3 PrismaNative in a separate Minecraft 1.21.11 Fabric instance.
Put `PrismaNative-MaterialWater-M3.zip` unextracted in `shaderpacks`, activate
it in-game. Real test: water ripples (not glass), bright lava/emissive blocks,
terrain and clouds; observe logs, frame stability, day/night and transparent
textures. The shader may be selected and pass CPU tests yet fail on Android GPU.

---

# PrismaNative 0.5.0-alpha — Android native terrain + cloud pipelines

This is an experimental **renderer feature build**, not a desktop shader
compatibility layer and not a finished PC-equivalent shader engine.

**New implementation beyond v0.4:** 

- Native pack ZIP format 1 now optionally includes a complete **cloud vertex +
  fragment pair** in `shaders/basic/clouds/clouds.vsh` and `clouds.fsh`.
  Old terrain-only packs remain valid and leave VulkanMod's clouds untouched.
- A second independent SPIR-V contract verifies VulkanMod's
  `POSITION_COLOR` cloud vertex format and two UBO layouts. Invalid cloud
  shaders reject the entire new generation before any pipeline activation.
- Cloud SPIR-V gets its own isolated cache namespace and real shaderc tests.
- The engine builds a second GraphicsPipeline using VulkanMod's stock
  `basic/clouds/clouds.json` UBO descriptors; this does **not** replace the
  main render pass or its images.
- A narrow CloudRenderer VBO.bind hook chooses the native cloud pipeline
  **after** VulkanMod configures cloud blend/depth/cull state. Failed preflight
  switches back to stock, disabling both custom pipelines as one generation.
- Existing rollback, interrupted-activation journal, frame-delayed Vulkan
  resource retirement and in-game pack selection remain.

The new `PrismaNative-Cloudscape-v0.5.zip` exercises *actual independent
terrain+cloud stages*, and is not merely a tint file for terrain. It changes
Minecraft's **cloud geometry** appearance, not the sky background.

### In-game debug signal

After a successful cloud VBO hook selection, the PrismaNative Options screen
reports `Native cloud shader selected at cloud VBO bind` and
`config/prismanative/environment-report.json` gets
`cloudVboBindSelections > 0`. This proves the engine selected a custom cloud
pipeline at a renderer binding point, **not** that a GPU frame rendered
correctly or that the driver stayed stable.

**NOT YET IMPLEMENTED:** whole-sky background shaders, sun shadow-map draw
pass/receiver, water-specific materials/refraction/reflections, or a multi-pass
postprocessing render graph. These need GPU resource/pass integration and
probably a material identity channel. Do not represent this engine as already
supporting those effects.

### Live testing

Use a separate Minecraft 1.21.11 Fabric profile, exactly one supported
SurfaceRecovery or official VulkanMod renderer JAR, and one PrismaNative JAR.
Copy the Cloudscape ZIP to `shaderpacks/` without extracting. Select it in
Options → PrismaNative → Apply/Reload, then enter a world with clouds enabled.
Verify terrain + cloud visuals, distance fade, render mode FAST/FANCY, world
reload and orientation changes. A working v0.4 shader does not prove this new
cloud path works on Android: no live Adreno GPU acceptance claim is made.

---

## Pad7 SurfaceRecovery compatibility variant (separate test build)

This branch retains PrismaNative v0.4's native terrain engine unchanged except for the renderer binary-certification allowlist. It adds **exact hash + Java bytecode signature** acceptance for three independently inspected Pad7 SurfaceRecovery VulkanMod JARs:

- Pad7_VulkanMod_PrismaLite_SurfaceRecovery_Fixed2.jar — SHA256 `9762ef533da4f795084b29d178ad6ba5d45c3866848787621b43b73766d62738`
- active-vulkanmod-before-beryl-compat.jar — SHA256 `297b4eb7d5ed3b6cc10befd09f37380272a883e6d15824da89333d126aa20bb4`
- locally saved SurfaceRecoveryFix.jar — SHA256 `5514c7c23f98874c48f11162f2f9124bd3386bf555017da6d6a7457ffb1ab9f1`

The official pinned Vul release remains accepted. Unrecognized JARs, including the much more extensively modified retry8 build, remain rejected. Compared with the official JAR, these reviewed SurfaceRecovery builds change swapchain/surface-related code and the early-Z shader path, but preserve every required PrismaNative method signature. This is **not** an in-game Vulkan/GPU certification.

Only install **one** VulkanMod and **one** PrismaNative JAR in a separate Minecraft 1.21.11 Fabric test instance. Validate Identity before Daylight. Do not install this alongside the original v0.4 PrismaNative or overwrite any working launcher profile.

---
# PrismaNative Engine 0.4.0-alpha

Experimental native **terrain** shader engine for Minecraft Java 1.21.11,
Fabric Loader 0.18.4+, Java 21 and VulkanMod Android. This implements M0/M1's
build, ABI gate and transactional terrain program path. Android GPU acceptance
is still pending; see [validation evidence](../docs/validation/M0-M1.md).

## Implemented

- Bounded native ZIP loading, strict paths/UTF-8, both stages, local includes and
  allowlisted VulkanMod light/fog includes. Existing format=1 v0.3 packs retained.
- In-game selection from **Options → PrismaNative...**; Apply/Reload, Disable,
  refresh catalog and status/error text. Copy ZIPs into the instance's
  `shaderpacks/` folder; there is no Android file picker yet.
- Separate shaderc compiler with owned native handles, Vulkan 1.2 / SPIR-V 1.5
  output, stage-pair/descriptor/UBO/push-constant validation and a bounded SPIR-V
  cache. Runtime uses the existing launcher/VulkanMod LWJGL natives.
- Stock VulkanMod pipelines are created untouched. A candidate becomes active
  only after its first lazy graphics-state variant is created successfully.
  Recoverable loading/compilation failures retain the previous/stock program;
  failure of a later active variant returns stock before that draw.
- Frame-slot retirement, partial-construction unwind, interrupted-activation
  journal and diagnostic JSON. GPU lifetime behavior still needs device tests.
- Original Daylight sample adds directional terrain lighting and atmospheric
  tint without an extra pass. Its artistic sun direction is fixed; it is not a
  world-time sun, shadow, water-reflection or full Prizma Visuals implementation.

No render graph, entity/sky shader replacement, PC GLSL translation, Bedrock
conversion, cast shadows, PBR or adaptive resolution is implemented. Compilation
and reload currently run synchronously on the renderer thread and can hitch.
No 60 FPS, thermal or image-correctness claim has been made.

## Test installation

Use an isolated Minecraft test profile. Replace its old PrismaNative JAR with
`PrismaNativeEngine-0.4.0-alpha.jar`; keep exactly one VulkanMod renderer.
This adapter accepts only the
[VulkanMod Android `Vul` 0.6.8 + 1.21.11 release](https://github.com/Endiq-jar/VulkanMod-Android/releases/tag/Vul)
whose SHA-256 is:

```text
36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977
```

Other renderer JARs, including the separately saved local surface-recovery
build, disable PrismaNative's backend hooks and report the mismatch. A shared
version label is insufficient. Keep a working recovery renderer in its existing
profile; use a separate test profile for this build. PrismaNative cannot fix
upstream renderer startup failures. The live Zalith profile/native set was not
modified or certified by this task.

Copy any of these ZIPs into `shaderpacks/` without extracting:

| Pack | Purpose |
| --- | --- |
| PrismaNative-Identity-v0.4.zip | Stock-source baseline for visual A/B testing |
| PrismaNative-Daylight-v0.4.zip | Original directional light / warm torch / distance tint experiment |
| PrismaNative-Natural-v0.3.zip | Preserved v0.3 natural light tint |
| PrismaNative-WarmTorch-v0.3.zip | Preserved v0.3 warmer block-light tint |

Open Options → PrismaNative..., choose a ZIP by clicking the pack button, then
Apply/Reload. Activation finishes when terrain is next drawn; a menu-only session
can remain at "awaiting terrain pipeline preflight". Successful activation saves
the selection. Disable retires the custom pipeline and restores stock selection.

Manual selection remains supported in `config/prismanative.properties`:

```properties
enabled=true
pack=PrismaNative-Identity-v0.4.zip
```

For recovery set `enabled=false` before restarting, or remove only PrismaNative.
Missing/bad configuration defaults to disabled. If the process exits during
activation or its first 120 submitted terrain frames, the next launch keeps
stock rendering. Explicitly select a pack again to retry. This probation is a
crash guard, not rendering validation. A native driver crash can require restart.

Diagnostics: `config/prismanative/environment-report.json`; recovery marker:
`config/prismanative/activation.pending`; SPIR-V cache:
`config/prismanative/cache/spirv/` (64 MiB budget). Only PrismaNative-owned config
and cache files are written. No gameplay, movement, controls, HUD or worlds are
changed. The sole menu addition is the Options entry.

## Build and tests

On Linux x86-64 with a full Java 21 JDK and Python 3:

```sh
python3 tools/fetch_backend.py
./gradlew build --no-daemon --console=plain
python3 -m unittest discover -s samples -p 'test_*.py' -v
bash tests/test_native_pack_source.sh
python3 tools/validate_spirv.py --root build/native-smoke
```

The last command requires `spirv-val` from SPIR-V Tools. The wrapper pins
Gradle 9.2.1, Loom 1.14.10 and the renderer digest. Dependency locks/checksums
are committed. Host JUnit tests deliberately require real Linux shaderc natives;
they are not silently skipped on unavailable platforms. The mod JAR bundles no
desktop native libraries. To test Android shaderc's C ABI separately, run
`tools/android_shaderc_smoke.py --help` against an existing Android library and
the expanded sources emitted by host smoke tests.

Output: `build/libs/PrismaNativeEngine-0.4.0-alpha.jar`, four ZIPs in `dist/`,
JUnit reports in `build/reports/tests/test/`, expanded GLSL/SPIR-V in
`build/native-smoke/`. GitHub Actions runs the Linux build/tests and uploads
artifacts. The prerelease also provides JAR, pack and evidence assets.
See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for provenance.
