# Original Android visual preset

Status: architecture proposal, 2026-10-30. No preset shaders are implemented by this task. No Prizma similarity score, Android GPU cost, or sustained frame rate has been measured. The v0.3 terrain examples remain prototype fixtures, not this preset.

## Art direction and reference status

Create an original `Prisma Natural` preset guided by the user's Prizma Visuals appearance priorities: warm daylight, expressive sunsets, convincing water, soft shadows and readable dark environments. Similarity is an aspiration requiring real reference captures; neither identical output nor negligible overhead is promised. Shader source, textures, LUTs and noise assets must be authored for PrismaNative or individually licensed.

No authoritative Prizma release/version or reference images were available for this audit. GitHub search found a similarly named landing-page repository, but it did not establish the creator, release or image provenance. It is not adopted as a visual reference. No proprietary source or assets were downloaded. Before tuning for similarity, record an authorized creator release or user-provided capture set with pack version, Bedrock version, render settings, biome, weather, time, FOV and camera position. Do not describe screenshots from an unverified repost as ground truth.

Bedrock documentation informs the kinds of material and environmental parameters that can be represented; it does not establish how Prizma implements its appearance. For example, [documented atmosphere controls](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/AtmosphericsCustomization.md) and [water controls](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/WaterCustomization.md) express artistic intent without providing RenderDragon's complete rendering equations. Those files are pinned to the audited documentation revision, independently of the Java target version.

## Rendering prerequisites

Use the VulkanMod backend and shared render graph described in [ARCHITECTURE.md](ARCHITECTURE.md). Preserve existing blocklight/sky-light data as the initial baked lighting baseline. Additional light contributions affect rendering only; they never modify block light levels, spawning, gameplay, player controls or worlds. Final world grading/upscale happens before the original native-resolution GUI/HUD draw.

The current compressed terrain template does not supply the normal, tangent basis, material classification or independent lighting inputs required by the full preset. Those must be supplied and verified in M3. Inferring all material behavior from tinted `vertexColor`, or treating all translucent geometry as water, is insufficient. A face normal can be reconstructed for selected terrain paths, but mapped normal textures require a tested UV-aligned basis on every supported face and model.

Use linear scene color internally, explicit SRGB albedo decode and data-texture treatment, a single exposure convention, and exactly one tone-map/output-encoding step. Start with fixed day-dependent exposure. Automatic exposure is optional later because it requires scene statistics, introduces temporal behavior and can destroy cave/night balance if unconstrained. The baseline must remain useful when optional effects are disabled.

Milestone IDs refer to [IMPLEMENTATION_ROADMAP.md](IMPLEMENTATION_ROADMAP.md): M0 pins the toolchain/ABI; M1 establishes recoverable terrain integration; M2 establishes world resources and GUI ordering; M3 adds shader families/material data; M4 adds the initial shadow path and authored preset; M5 adds settings; M6–M7 add PC translation/rendering semantics; M8 adds Bedrock conversion; M9 measures and tunes quality profiles. Native preset work does not depend on PC-pack translation or Bedrock import.

## Ten visual priorities

| Priority | Original rendering design | Inputs and earliest dependency | Main limitation / acceptance evidence |
|---|---|---|---|
| 1. Natural, warm sunlight | Warm direct sun with restrained cool sky fill; preserve neutral albedo and texture detail. Do not apply a uniform orange tint to the frame. | Face/material normal, sun direction, separate sky/blocklight, shadow visibility; M3–M4. | Verify neutral surfaces at noon and sunrise, and that sun lighting does not illuminate sealed caves. |
| 2. Realistic daylight and atmospheric color | Analytic zenith/horizon sky, inexpensive scattering-shaped lobes and weather-dependent sky fill. Evaluate sky in its geometry path and share coefficients with fog/water reflection. | Sky family, camera direction, dimension, time, weather; M3–M4. | No physical multiple-scattering claim. Check sky/terrain continuity, rain and dimension transitions. |
| 3. Sunsets and sunrises | Smooth day curves for solar color/intensity, horizon warmth and sun-lobe width; retain a cooler upper sky. | Same sky/lighting inputs; M3–M4. | Avoid exposure jumps across cyclic time seams; inspect a full day cycle and moving camera. |
| 4. Convincing water | Two to four analytic normal components, Fresnel sky reflection, sun glint, depth-dependent absorption when valid depth exists. Optional bounded scene-color refraction later. | Explicit water material, normal/world position, opaque depth and sky function; M3–M4. | Sky reflection cannot reflect shoreline objects. Refraction needs an opaque-color snapshot and measured bandwidth. SSR is optional M9 work after its prerequisites, not baseline fidelity. |
| 5. Soft directional shadows | One stable sun shadow map initially, snapped light projection, slope-aware bias, alpha-tested foliage and a small PCF kernel. Fade outside the bounded shadow region. | Shadow caster replay, light matrices, depth image/sampler/barriers; M4. | Small-map PCF is limited softening, not physically varying penumbrae. Test acne, detached shadows, foliage, entity coverage and movement shimmer. |
| 6. Natural torch and emissive lighting | Warm response from existing baked local light and emissive surface material. Optional bounded visual point-light highlights, selected using chunk-local candidates. | Unmodified Java lightmap, emissive/material lookup; M3–M4. Additional point-light budget M9. | Scalar baked light does not reveal source color/direction. Surface emission is not automatic world illumination; unshadowed point lights can leak through walls. |
| 7. Atmospheric distance fog | Analytic distance/height fog, weather and medium-specific parameters; apply consistently to world geometry using shared coefficients. | Distances/world position, biome/weather/medium, scene-family coverage; M3–M4. | No terrain-aware volume or light-shaft claim. Validate cutout/translucent objects, far terrain and sky boundary. |
| 8. Improved cave atmosphere | Cool restrained ambient floor conditioned by existing sky exposure, richer emissive contrast and local fog only when the scene context supports it. | Separate sky/blocklight, dimension/medium and materials; M3–M4. | An ambient floor is artistic visibility, not GI. Preserve darkness/status-effect rendering signals; avoid brightening every cave globally. |
| 9. Balanced darkness at night | Limited moonlight/sky fill, low but readable luminance floor and bounded exposure transitions. | Time, weather, sky visibility and existing effects; M3–M4. | Night is an authored tradeoff, not a promised Bedrock match. Test moonlit fields, caves, rain and transitions separately. |
| 10. Optional PBR enhancements | Optional normal/MERS inputs, conservative roughness and metallic response, lightweight thin-surface foliage lighting. | Material IDs, UV basis, atlas/mips and data textures; M3; authored tuning M4, import M8. | No displacement/parallax, spectral transport or universal texture-pack coverage. Verify asymmetric normals and rough/metallic/emissive ramps. |

For known Bedrock materials, M8 may translate [MER/MERS intent](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Reference/Content/TextureSetsReference/TextureSetsConcepts/TextureSetsIntroduction.md) into the same internal materials. That is a separate compatibility claim from the appearance of this authored preset.

## Passes, cost drivers and cutoffs

Aim for a bounded sun-shadow pass, VulkanMod's existing world draws with authored family shaders, then one shared world resolve/tone-map/upscale stage before GUI. This is a scheduling goal, not permission to duplicate VulkanMod's entire world pass. Preserve transparent ordering and alpha testing. Capability and render-graph validation must reject missing inputs before activation.

| Effect | Extra work / resources | Cost control and cutoff |
|---|---|---|
| Analytic sky, sunlight and fog | Additional ALU in existing sky/material draws; small frame uniforms. | Compile unused features out; avoid per-fragment scene-wide searches and volumetric ray marches. Fog must not be repeated in a final pass. |
| Shadow map | Additional visible caster geometry, depth attachment, descriptor and filtered reads. CPU submission cost can dominate at distance. | Independently bound caster distance; small PCF kernel. Retain correct alpha tests. Reduce distance/resolution before adding cascades; measure each change. |
| Analytic water | Normal ALU plus sky/glint evaluation; depth sampling when absorption is enabled. | Static 2/3/4-component variants; no 28-octave loop. Disable depth absorption if the opaque-depth contract is unavailable, with an explicit visual downgrade. |
| Refraction | Sampled opaque scene color, with copy/resolve/store traffic depending on graph ownership. | Off initially. Enable only after correct depth rejection and edge handling; benchmark lake-wide screen coverage. |
| PBR maps | Extra material texture reads and atlas/metadata memory; potential geometry/vertex-format cost. | Optional mapped materials; cache material selection and use mipmapped compact data. Measure full scene coverage, not only a close-up block. |
| Point lights | Candidate collection, light UBO and per-fragment evaluations; shadowed lights would add substantial passes. | Off in Performance. Hard candidate count/radius; no full-world scan each frame. Reject a light mode that produces conspicuous wall leaks rather than hiding them in grading. |
| Bloom | Downsample/blur and sampled intermediates. | Off by default; optional quarter-resolution pyramid shared with other justified work. No duplicate final-color pass just for grading. |
| SSAO | Depth/normal reads, half-resolution intermediate and bilateral resolve. | Existing geometry/lightmap shading first. Optional M9 experiment; no inferred benefit until timed and visually assessed. |
| SSR | Opaque depth/normal/color inputs, ray steps, half-resolution reflection intermediate, resolve/fallback; history only if separately justified. | Optional M9 experiment. Begin with at most 16 bounded steps plus at most 4 refinement steps; offscreen/disocclusion falls back to sky. No offscreen-object reflection promise. |

M9 should reject optional additions that cannot fit the measured incremental GPU/CPU budget for their profile. Record A/B deltas, image benefit and memory before keeping an effect. If an imported PC pack requires a pass, do not silently delete that pass to meet this native preset's cost goals; use a documented pack profile or declare the incompatibility.

## Provisional quality profiles

These values are experiment starting points, not Pad 7 recommendations or measured performance. Display the actual internal pixel dimensions. Scaling a high-resolution tablet display by a percentage alone can still leave an expensive pixel count. The working resolution is independently selectable from the display; GUI stays at the original presentation resolution.

| Setting | Performance | Balanced | Quality |
|---|---|---|---|
| Initial world working resolution | 1280×800 | 1600×1000 | 1920×1200 |
| Adaptive scale experiment | 0.60–1.00 of selected working resolution | 0.60–1.00 | 0.60–1.00 |
| Sun shadow map | 512² | 1024² | 1536² only after capability/memory checks |
| Initial shadow distance | 24–32 blocks | 48 blocks | 64 blocks |
| PCF upper bound | 4 comparison samples | 4 comparison samples | 9 comparison samples |
| Analytic water components | 2 | 3 | 4 |
| Reflections | Analytic sky + sun | Analytic sky + sun | Sky + optional measured half-resolution SSR |
| Refraction | Off | Off initially | Optional, after graph validation and A/B timing |
| Ambient shading | Existing vertex/lightmap baseline | Existing baseline | Optional measured half-resolution SSAO |
| Additional visual point lights | Off | Up to 4, if viable | Up to 8, if viable |
| Bloom | Off | Off by default | Optional quarter resolution |
| PBR | Optional selected materials | Optional normals/MERS | Optional wider mapped coverage |
| Fog/sky | Analytic | Analytic | Analytic; volumetrics remain separate work |

All tiers preserve the original art direction. No tier can claim the ten priorities are delivered before its prerequisite milestones pass. Performance remains selectable with shadows off as an explicit user choice; it must not label baked geometry shading as directional shadows. A profile is a declared feature set, not an automatic promise to sustain 60 FPS.

Use GPU time and thermal state to lower world resolution slowly with hysteresis after M9 validation. Reduce optional SSR/AO/bloom and shadow distance independently when their cost dominates. Avoid recompiling shaders or reallocating images every few frames. Resize only at controlled boundaries with at most one candidate generation and retire old resources after GPU completion. Any later pool of cached extents must fit the measured memory budget; do not preallocate every scale. Freeze exposure during comparative captures and suspend adaptive quality for repeatable benchmark runs.

## Planned authored files and delivery

The following are proposed files, not present implementation or a replacement for the v0.3 samples. All paths are relative to the repository root; the entire preset remains within `shader-engine/`.

| Proposed file/component | Responsibility / milestone |
|---|---|
| `shader-engine/src/main/resources/assets/prismanative/presets/prisma-natural/preset.json` | Native preset manifest, capability requirements, family programs and declared graph resources; M4, using M0–M3 contracts. |
| Same directory: `profiles.json`, `options.json` | Explicit Performance/Balanced/Quality values and typed user options; initial M4 declarations, M5 UI binding, M9 tuned values. |
| Same directory: `shaders/include/lighting.glsl`, `atmosphere.glsl`, `fog.glsl`, `water.glsl`, `material.glsl`, `color.glsl` | Original reusable math with one defined coordinate/color convention; M4. Exact entry stages follow the validated M3 program ABI. |
| Same directory: `shaders/terrain.vert`, `terrain.frag`, `entity.vert`, `entity.frag`, `sky.vert`, `sky.frag`, `water.vert`, `water.frag`, `shadow.vert`, `shadow.frag`, `resolve.vert`, `resolve.frag` | Planned authored program families. Add particle/cloud/weather variants only against their verified M3 bindings; M4 must report actual coverage rather than assume shared layouts. |
| `shader-engine/src/main/java/org/pad7/prismanative/effects/BuiltinPresetRegistry.java` | Select bundled preset through the normal loader and validated program/resource contracts; M4. |
| Same package: `DaylightCurves.java`, `VisualEnvironment.java` | Bounded CPU-side environment interpolation and read-only world rendering state; M4. |
| `shader-engine/src/test/java/org/pad7/prismanative/effects/` | Day seam, finite-value, profile-capability and option tests; introduced with M4. |
| `shader-engine/tests/visual/` | Original fixture manifests, capture metadata and comparisons; M3 onward. Worlds/captures themselves are separately supplied test artifacts, not edits to user worlds. |

Expected M4 artifact: a remapped Fabric mod JAR containing the original native preset plus its versioned manifest/options, shader source/SPIR-V provenance, capability report and device smoke-test results. Optional standalone preset ZIP can be generated by the same authored source pipeline once the native format is stable. No shader or binary artifact is produced by this architecture-only task.

Acceptance requires compiled/reflected ABI agreement, supported family coverage, real shadow visibility, deterministic reload/fallback, correct scene/GUI ordering, reference captures and measured overhead on the chosen device stack. Passing Gradle does not establish these properties. M9 produces revised profiles, benchmark CSV/JSON and visual-comparison records; its artifact must retain the exact tested JAR/driver/config hashes.

## Quantitative reference and validation protocol

1. Establish an authorized Prizma version and reference set. Record source URL/release/hash and rights for any captures retained. Until that exists, label visual tuning as original art direction; do not publish similarity percentages.
2. Capture a disposable fixture scene set without modifying user worlds: noon grass/stone and neutral patches; low-sun forest; sunrise lake; underwater shoreline; torch cave; unlit cave entrance; rain; moonlit field; and mixed water/glass/particles/entities. Save camera/FOV/time/weather/biome, world seed where relevant, mods/JAR/driver hashes, exposure, resolution, render/shadow distance and all options.
3. For same-engine regressions, compare lossless images using SSIM and difference maps with a documented mask for nondeterministic elements. For Bedrock-to-Java comparison, use matched semantic regions; differing geometry, texture layouts and camera paths make whole-frame SSIM an unreliable fidelity score.
4. Measure neutral-patch white balance and ΔE2000 after documented SRGB conversion, sky hue/chroma, lit-to-shadow luminance ratio, shadow edge width in world/screen units, water highlight width/intensity, fog transmittance versus distance, and cave/night luminance percentiles. The initial measurements establish targets; none are invented in advance. Record both aggregate error and failure images.
5. Review video for shadow shimmer, water motion, material mip shimmer and exposure/biome transitions. Static similarity does not establish temporal quality. Use the same documented SDR display/capture settings and disable adaptive display color shifts for the comparison session where possible.
6. For each tier, run feature-off/on A/B measurements and sustained 20–30-minute sessions on non-root Pad 7/Android 16/ZalithLauncher2/Java 21 with the exact VulkanMod JAR pinned by M0. Record GPU/CPU frame times separately, p50/p95/p99, compile/reload spikes, current/peak texture and buffer memory, thermal status, power state and ambient conditions. Identify unavailable hardware counters instead of substituting guesses.

The aspirational 60 FPS target permits about 16.67 ms for an entire frame, not for shader effects alone. Baseline CPU/GPU measurements determine the remaining budget. Report visual quality, GPU time, CPU time, memory and thermal stability separately, following [ANDROID_OPTIMIZATION.md](ANDROID_OPTIMIZATION.md) and [TESTING_STRATEGY.md](TESTING_STRATEGY.md).
