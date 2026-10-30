# PrismaNative compatibility contract

Audit date: 2026-10-30. Baseline: `pad7/prismanative-v03`, commit `3c24b3fcc6bffb90280d40f1db8a7f31da2144c8`. This document separates source behavior, proposed scope and verified rendering. **No shader pack has verified PrismaNative rendering compatibility in this audit.** A loader test, valid SPIR-V module or successful Gradle build does not establish it.

Milestone names refer to [IMPLEMENTATION_ROADMAP.md](IMPLEMENTATION_ROADMAP.md). Tests and capture procedures are expanded in [TESTING_STRATEGY.md](TESTING_STRATEGY.md).

## Present baseline and version boundary

| Component/input | Present source behavior | Verified rendering | Next gate |
| --- | --- | --- | --- |
| Native ZIP with `prisma-pack.properties` (`format=1`, `target=vulkanmod-terrain`) | `NativePackSource` loads exactly `shaders/basic/terrain/terrain.vsh` and `.fsh`; bounds manifest/stage reads and takes a launch-time immutable snapshot | None | G0 exact backend ABI, then G1 pair/pipeline transaction |
| Included Natural/WarmTorch v0.3 packs | Terrain GLSL uses the existing packed lightmap; no new shadow, water or dynamic-light system | None | Identity/diagnostic device captures before visual comparison |
| Disabled, missing or structurally rejected native pack | Returns no override, retaining VulkanMod's source | Runtime fallback not proven | Test loader errors separately from GPU compile/pipeline errors |
| Syntactically invalid native GLSL or incompatible descriptors | May reach VulkanMod compilation/pipeline creation; current loader does not recover from it | None | Candidate pipeline validation and generation rollback in M1 |
| Pack settings/reload | `enabled` and filename in `config/prismanative.properties`, read once per launch | None | M5 selection, persistence, reload and error screens |
| PC OptiFine/Iris shader ZIP | No frontend or runtime semantics | None | M6 deliberately restricted subset; M7 multipass/MRT |
| Bedrock `.mcpack`/`.mcaddon` | No importer | None | M8 resource-only conversion, after material/world paths |
| Other VulkanMod versions/renderers | `fabric.mod.json` presently accepts `vulkanmod: "*"`; this is too broad to establish compatibility | None | Reject unknown ABI before interception; add tested adapter profiles |

The source-matched investigation is [Endiq-jar/VulkanMod-Android at `6339b8928c67707816360690460202a1122d0a25`](https://github.com/Endiq-jar/VulkanMod-Android/tree/6339b8928c67707816360690460202a1122d0a25), declaring 0.6.8+1.21.11-dev-android. Its release `Vul` points to `a43c82539b07ce52f98b172c1d0eb3aea31bac4d`. Read-only Termux inspection found a saved current-profile JAR matching the release digest and a distinct local recovery build; [ARCHITECTURE.md](ARCHITECTURE.md) records both hashes and the existing dirty renderer worktree. The live selected profile/native set remains unverified. A version label does not identify that JAR: M0 records actual SHA-256, bytecode signatures, launcher native libraries, Java runtime, GPU/driver and enabled logical-device features. Minecraft 1.21.11, Fabric and Java 21 remain the initial target. Linux ARM64 and Android ARM64 native libraries are not interchangeable evidence.

## Java shader compatibility: semantics before compilation

All planned entries below remain unimplemented/unverified in PrismaNative. A feature becomes supported only for a named backend ABI, device capability set, pack hash and option/profile combination after its gates pass. Reject a required unsupported feature before activation. Optional approximation needs an explicit report and a user-selected degraded profile; never silently remove a pass or return fabricated vertex/uniform data to make compilation succeed.

| Pack feature | Planned contract | Blocking dependency / acceptance gate |
| --- | --- | --- |
| ZIP/directory layout and includes | Confined virtual pack filesystem; deterministic root selection, relative/absolute pack includes, bounded expansion, source maps and actionable include errors | G1 archive bounds; G5 include semantics, cycle/traversal fixtures |
| GLSL preprocessing/macros | Defined version/environment dialect; option substitutions before dependent expansion; stage/device capability defines match actual compiler/runtime support | M6; compare chosen dialect on guarded/conditional includes and unsupported extension branches |
| Legacy GLSL 120/compatibility syntax | Parse/lower only documented built-ins and texture calls; upgrade to Vulkan-compatible declarations | G5; no blanket promise for every GL version/extension |
| Vertex + fragment stages | First PC subset; link a complete pair and validate locations, types, interpolation, descriptor layout and fragment outputs | M6 after material/world contracts; isolated-file compile is insufficient |
| Geometry/tessellation stages | Unsupported initially; later only with backend implementation and enabled device features | GraphicsPipeline currently creates vertex/fragment modules; shaderc stage enums alone do not add renderer support |
| Compute, SSBOs, storage images, atomics | Unsupported initially; later feature-specific scheduling, limits, descriptors and memory dependencies | Separate milestone after M7; explicit execution/barrier tests, memory and GPU cost |
| gbuffers program families/fallbacks | Named terrain, entities, block entities, particles, water, sky, clouds, weather, hand/world effects as paths are implemented; deterministic documented fallback chain | M3 world-family registry before broad compatibility; report every family still using stock rendering |
| Compressed terrain attributes | Preserve section/instance indexing, light decoding, alpha test and chunk fade; add genuine normals/tangents/material IDs/mid-UV data where required | M0/M3. Current 16-byte format lacks those extra inputs; guessed zeros are not compatibility |
| Uniform values and update frequency | Typed catalogue with explicit ownership and tick/frame/draw lifetimes; current/inverse/previous matrices, time, camera, biome, fog, weather, IDs and texture sizes only when supplied correctly | G2/G5; previous-frame data reset on reload/resize/teleport as specified, not stale allocation contents |
| Samplers and aliases | Map albedo/lightmap/overlay, colortex/depth/shadow/noise/custom resources to typed descriptors and actual filter/address/compare state | G2/G5; name aliases do not excuse type/compare-state mismatches |
| Coordinate conventions | One defined conversion between GL pack clip space and backend projection, Y/UV origin, `gl_FragCoord`, depth reconstruction and shadow matrices | G2/G5 GPU axis/depth fixtures; avoid duplicate Z or Y conversion |
| One color output | Initial native/PC forward subset; output 0 maps to its declared graph attachment | G1/G2; test correct target and final image, not just pipeline construction |
| MRT and `DRAWBUFFERS`/`RENDERTARGETS` | Explicit output-location to logical-target routing, including noncontiguous targets; enforce per-format/attachment/device limits | M7. VulkanMod helper framebuffer/render pass/pipeline currently assume one color attachment; targeted reviewed backend extension required |
| `colortexN` formats, sizes and filtering | Validate numeric type, renderable/sampleable/filterable support and per-target extent. Explicit equivalence rules only; reject non-equivalent format substitutions | M7; integer-vs-float, sRGB/linear, blending and unsupported format fixtures |
| Color ping-pong and clear flags | Compile read/write generations across ordered passes; explicit flip directives, clear colors, clear=false history and resizing semantics | G6. Do not sample a simultaneously attached image; history is not transient aliasable storage |
| `depthtex0/1/2` and hand/translucency boundaries | Separate depth snapshots at the semantics required by supported programs; expose only implemented snapshots | G2/G6; opaque/translucent/hand geometry labeled in diagnostic images |
| Shadow maps | Real light-view caster traversal, shadow matrices/depth, cutout parity, compare/noncompare samplers and requested settings within limits | M4 then PC gate G6; camera-frustum-only geometry misses offscreen casters |
| Deferred/composite/final/begin/prepare chains | Preserve pack ordering, dependencies, target flips, mip requirements and per-pass state; execute each required pass once | M7/G6. Optimization may fuse only when semantic equivalence is demonstrated |
| Alpha test, blend/depth/cull/color masks | Lower shader alpha discard and validate complete pipeline state, including per-attachment blending where needed | G1/G6; a fragment source cannot describe all renderer state |
| Custom 2D/3D/cube textures and images | Start with documented 2D formats; validate sizes, mip levels, dimensions, numeric types and memory budget. Add 3D/cube paths separately | M7+; no automatic volume-to-atlas rewrite without tested sampling equivalence |
| Block/entity/item IDs and PBR maps | Explicit mappings, atlas UV/provenance, normal handedness, tangent basis and mip filtering; unrecognized IDs reported | M3 and later PBR fixtures; renderer data must exist before translator advertises it |
| Pack options/profiles/menu layout | M5 provides a generic/native typed settings model and UI; M6 adapts PC discovery, inheritance, program disabling/conditions and menu metadata into it. Key compiled artifacts by effective options | M5/M6; changing settings revalidates required features and resource budgets |
| Custom uniform expressions | Later typed expression graph with cycle/type errors and defined update timing | No arbitrary Java/script execution; tests must include dependencies, tick/frame timing and rejected operators |
| Iris feature flags/extensions | Advertise only actual implemented semantics, never copy Iris's feature list to bypass a pack check | G0/G5; unsupported mandatory features reject with the exact feature name |
| GL-specific vendor extensions, bindless handles, proprietary binaries, runtime GL state queries | Unsupported unless deliberately implemented as an equivalent portable feature | An OpenGL translation layer is not part of the initial Vulkan architecture |

Iris's source establishes why pack management, source transforms and rendering semantics are separate systems: [ProgramSet](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/shaderpack/programs/ProgramSet.java), [TransformPatcher](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/pipeline/transform/TransformPatcher.java), [RenderTargets](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/targets/RenderTargets.java), [CompositeRenderer](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/pipeline/CompositeRenderer.java). These were inspected on its target-matching 1.21.11 branch. Current default 26.1 (`bff1e69cb6c5519d8745784aa9c8b92984de67e7`) was also checked for the continuing AST/dependency approach.

The minimum PC frontend must emit a typed program/resource plan, not just patched strings: pack metadata and normalized sources → linked stage contract → required draw data/resources/state → supported render graph → Vulkan GLSL/SPIR-V → reflected contract validation → candidate pipeline generation. Backend draw data and descriptor allocation stay outside text translation.

## Bedrock visual conversion

Bedrock resource import converts documented visual intent into PrismaNative materials and graph settings. It does not run RenderDragon. Schema version, manifest minimum engine version and capability requirements are independent of Java's game version. Every row below is a **planned M8 conversion**, with rendering dependent on the corresponding material, world, shadow or lighting path.

| Resource/feature | Proposed first result | Required handling / declared limitation |
| --- | --- | --- |
| `.mcpack` | Structural resource-pack import | Inspect manifest module types, dependencies and limits; extension alone is insufficient |
| `.mcaddon` | Select and import eligible resource members | Bounded nested archive depth; deterministic dependencies/priority. Report behavior/script/world members and never install or open them as worlds |
| `manifest.json`, schema/version | Known schema dispatch and validation | Unknown required schema blocks activation; report unknown optional fields rather than silently dropping them |
| Vanilla block albedo/opacity | Data conversion for explicitly mapped Java resources | Mapping must include faces, variants, animation and source pack identity; report unmapped identifiers/UV layouts |
| `minecraft:texture_set` color and constants | Preserve documented image/numeric/hex forms | JSON constant ranges are documented 0–255 forms, not presumed linear floats; validate layer dimensions and image budgets |
| MER/MERS | R=metalness, G=emissive, B=roughness, optional A=subsurface | Data maps stay linear; MERS alpha is not opacity. MER and MERS are mutually exclusive; normalize metalness/subsurface dominance with documented tie rule |
| Block normal maps | Data conversion after tangent/UV/handedness validation | Asymmetric normals on every face; no guessed green-channel flip. Requires M3 material inputs and atlas normal mip handling |
| Heightmaps | Report approximation as derived normals | Mutually exclusive with normal input; single-channel validation. No implied displacement/parallax; reject invalid item use under the schema |
| Subsurface | Approximate thin-surface response | Thickness/transmission model differs; document the visual approximation |
| `pbr/global.json` defaults | Apply known material fallback values | Distinguish block/actor/item/particle defaults and per-material/pack-stack precedence |
| Texture references and stack overrides | Resolve referenced maps within their defining pack | Do not combine a definition from one pack with arbitrary higher-priority images; preserve provenance |
| Sun/moon/ambient/lux settings | Calibrated translation to internal linear lighting/exposure | Lux cannot become a lightmap multiplier. Different BRDF/exposure/sky equations imply approximate appearance |
| Local/static/point lights | Bounded visual-only approximation | Old `point_lights/global.json` and newer `local_lighting/local_lighting.json` use distinct schema readers; scalar Java lightmaps do not identify colored light sources. No gameplay light changes |
| Time keyframes | Known fields and cyclic linear interpolation | Bedrock phase: 0 noon, .25 sunset, .5 midnight, .75 sunrise. Test numeric-key ordering, duplicate-equivalent keys, seams and phase conversion |
| Client biome overrides | Explicit biome mapping and supported precedence | Camera-based atmosphere/grading differs from geometry-based water blending; do not interpolate boolean/operator choices as floats |
| Atmosphere/sky/sun glare | Approximate analytic sky from documented artistic parameters | No claim to reproduce proprietary RenderDragon equations exactly |
| Distance/height/water fog | Approximate supported distance/unit/transition behavior | World `/fog` command stacks and world volumes are unsupported. Terrain-aware volumetric shafts remain unsupported initially |
| Water concentrations/absorption/waves | Calibrated absorption and capped analytic normal waves | Particle concentrations do not provide a public spectral model. Report octave caps and profile downgrades; preserve water depth/transition semantics |
| Caustic sprite sheets | Optional mapped material modulation | Validate square frame layout, list, dimensions and timing; source assets require authorization/provenance |
| Color grading/tone mapping | Known numeric controls; report operator/exposure approximations | Avoid double gamma/sRGB. Mojang's `generic` curve is not exact without a verified equation; average-luminance semantics need their own implementation |
| Cubemaps | Later sky reflection data conversion | Face orientation/mips/encoding fixtures; honor documented dimension applicability. Volumetric-scattering flags remain unsupported |
| Shadows | Approximate style/quantization using PrismaNative's shadow path | M4 caster/depth/filter correctness prerequisite; JSON does not itself create shadows |
| Reflections | Approximate analytic sky reflection initially | Screen-space/terrain reflections require implemented, separately measured techniques; no promise of offscreen SSR content |
| Entity/item/particle PBR and custom geometry | Unsupported in first importer unless explicitly mapped and tested later | Different UV/model conventions; texture filename similarity is not a mapping |
| Behavior packs, scripts, Molang gameplay logic, custom blocks, world conversion | Unsupported/out of scope | Do not change gameplay, controls, server behavior or user worlds |
| RenderDragon binaries/material shader internals, encrypted assets | Unsupported | No universal binary translation or extraction of protected content |

Primary schema evidence is pinned to [MicrosoftDocs/minecraft-creator `1ee68c332206196f4fa177c32b55a0f5dad54354`](https://github.com/MicrosoftDocs/minecraft-creator/tree/1ee68c332206196f4fa177c32b55a0f5dad54354): [texture sets](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Reference/Content/TextureSetsReference/TextureSetsConcepts/TextureSetsIntroduction.md), [lighting](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/LightingCustomization.md), [biomes](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/BiomeCustomization.md), [water](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/WaterCustomization.md), [keyframes](https://github.com/MicrosoftDocs/minecraft-creator/blob/1ee68c332206196f4fa177c32b55a0f5dad54354/creator/Documents/VibrantVisuals/KeyFrameJSONSyntax.md). The inspected [MIT lighting starter](https://github.com/microsoft/minecraft-samples/tree/5e04b6f719c316b0611f569af0cab7d6e9a2fb26/deferred_lighting_starter/resource_packs/samp_dlstarter) uses older paths. Maintain explicit versioned aliases, not heuristic namespace repair. The conceptual texture-set reference documents constant forms that a shorter generated reference omits. `shadows/global.json` in documentation and `shadows/shadows.json` in the starter also need a deliberate alias fixture.

## Reuse and dependency decisions

| Component | Decision | Specific evidence / unresolved requirement |
| --- | --- | --- |
| VulkanMod terrain pipeline selection | Reuse behind a pinned internal adapter | [PipelineManager](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/shader/PipelineManager.java) has `setShaderGetter`/restore seam, but reinitialization resets it. It is not a stable public mod API |
| VulkanMod resources/commands | Use existing device, graphics queue, renderer command buffer and fenced retirement | [WorldRenderer](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/chunk/WorldRenderer.java) rebinds main target and hardcodes section UBO2; new targets/data require explicit integration, not only a shader getter |
| VulkanMod descriptor helper | Lower to one descriptor set, dense bindings and count=1 initially | [Pipeline](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/Pipeline.java) indexes its compact binding array by binding number and creates one set layout; sparse layouts/descriptor arrays need explicit lowering, extension or rejection |
| VulkanMod framebuffer/pipeline helpers | Single-color path first; reviewed MRT extension later | [Framebuffer](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/framebuffer/Framebuffer.java) limits color attachments to one; corresponding render-pass, blending and compatibility keys must change together |
| LWJGL/shaderc/glslang | Prefer already loaded native bindings; test before reuse | [SpirvCompiler](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/SpirvCompiler.java) has source-level target-environment argument, include-allocation lifetime and result-release concerns. Serialized/per-worker ownership and all error paths need review before reload |
| SPIRV-Cross | Reflection candidate; avoid redundant shader-language round trips | [SpirvShader](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/converter/SpirvShader.java) uses spvc. Matching Android native spvc availability is unverified; no matching binary was found in the audited source tree. Verify launcher's library or use a tested reflection alternative |
| SPIRV-Tools | Host validation first; optional device packaging only if justified | Pin target environment/version and validate declared capabilities. Native driver acceptance still requires device tests |
| Iris pack/options/value models | Selective extraction/reference after dependency/license inventory | Main LICENSE contains LGPL3. Renderer, GUI and GL state classes are not drop-in VulkanMod components |
| Iris glsl-transformer + ANTLR | Technically useful AST candidate; licensing decision required | [build](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/build.gradle.kts) uses glsl-transformer 3.0.0-pre3, ANTLR4 4.13.1, jcpp 1.4.14. [LICENSE-DEPENDENCIES](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/LICENSE-DEPENDENCIES) explicitly flags glsl-transformer AGPL3 distribution implications |
| jcpp | JVM preprocessor candidate | Pure Java avoids new native ABI; still bound expansion and confined includes, and inventory its license/dependencies |
| Vitrail pack/schedule/token translator ideas | Reuse concepts or isolate selected attributed code after audit | [ProgramTranslator](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/main/java/dev/vitrail/glsl/ProgramTranslator.java) links stages and merges resource contracts; [TargetSchedule](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/main/java/dev/vitrail/pack/target/TargetSchedule.java) models flips. LGPL-3.0-only, granular [NOTICE](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/NOTICE) obligations |
| Vitrail renderer/compiler mixins | Not directly reusable | [GlslCompilerMixin](https://github.com/avpbynf/vitrail-shaders/blob/7a3cdcbe1dfd7e04fb2b3021ee8352d341e7647e/common/src/mc26.2/java/dev/vitrail/mixin/GlslCompilerMixin.java) targets newer Mojang Vulkan classes. Its translator deliberately relies on that compiler's reflection/remapping rather than emitting most explicit bindings/locations |
| Bedrock reference assets | Inspect schemas; author original test assets | Microsoft sample code is MIT; MicrosoftDocs text is CC BY 4.0 and code has MIT terms. [Mojang bedrock-samples](https://github.com/Mojang/bedrock-samples/blob/15701fa9c13923f12662984c32c124327e40e3d3/LICENSE.md) assets are not a generally permissive fixture library |

VulkanMod provenance needs a per-file/native inventory before copying: the checked README says MIT, current LICENSE contains Apache-2.0, and LICENSE_VulkanMod_1.21.5 contains LGPL3. Do not select a project license from README wording alone. Architecture research authorizes no copying of proprietary OptiFine/Prizma Visuals code or assets.

One preprocessing difference must be preserved in tests: [Iris IncludeGraph](https://github.com/IrisShaders/Iris/blob/0a1fcaae55099356bf53410b4f5302753edb0ffc/common/src/main/java/net/irisshaders/iris/shaderpack/include/IncludeGraph.java) expands includes before macros and rejects guarded cycles, whereas Vitrail evaluates conditional includes against its macro environment. Calling both “GLSL preprocessing” does not make their edge semantics identical.

## Compatibility report before activation

Produce a versioned machine report and a readable screen summary for each source hash + backend ABI + chosen profile. Cache it only under that complete key. Reports distinguish parse/translation/pipeline/render evidence and must not summarize “ZIP opened” as “compatible.”

Required report fields:

- Engine/report schema version; original archive hash; pack ID/version/license/provenance; imported resource members and stack precedence; source schema versions.
- Minecraft/renderer JAR hashes, backend adapter, Java/native toolchain and compiler/translator versions; GPU/driver/capabilities when actually tested; effective options/profile and resource budget.
- Per feature: source path, JSON pointer or program/material identifier, required capability, result (`supported`, `approximated`, `unsupported`, `invalid`, `untested`), reason and output binding/resource; chosen downgrade and lost behavior.
- Independent evidence fields (`parsed`, `translated`, `spirvValidated`, `pipelineCreated`, `renderCompared`, `androidValidated`), test-result references and date. A supported **data conversion** must say that scope; it cannot imply a supported rendered effect.
- Counts of entries/materials/biomes/program families mapped and unmapped, all required unsupported features, selected stock-renderer fallbacks, memory estimate and activation decision.

Proposed entry, **not a current result**:

```json
{
  "source": "water/clear_water.json",
  "pointer": "/minecraft:water_settings/waves",
  "observedSchema": "1.21.90",
  "feature": "normal-wave complexity",
  "status": "approximated",
  "requires": ["world.water", "material.normal"],
  "output": "material.water.waveParameters",
  "profile": "Balanced",
  "reason": "Map to a bounded analytic wave model; source octave count exceeds profile cap",
  "lostBehavior": ["higher-frequency wave detail"],
  "evidence": {"parsed": false, "androidValidated": false}
}
```

The schema string/pointer are illustrative; implementation must emit the actual observed pointer/schema, never a guessed normalized location. Unsupported required resources prevent activation. Shader compile/pipeline errors retain the previous generation before commit. A native crash/device loss cannot be caught as a normal pack error: next-launch pending-pack recovery selects stock rendering and preserves the report/original pack.

## Gates and reference corpus

All gates are proposed acceptance work. A pack's report links to the gate results actually executed.

| Gate | Automated acceptance | Real Pad 7 acceptance |
| --- | --- | --- |
| G0 backend/toolchain | Exact signature and metadata checks; shaderc success/failure/include smoke fixtures; reflected native terrain descriptors/UBOs against the pinned ABI | Java 21/Android 16 native shaderc/spvc load, real VkPipeline creation, capability capture and stock-renderer baseline |
| G1 native pair transaction | Missing/oversized/duplicate/traversal archive cases; invalid GLSL, incompatible UBO/sampler/output; failed candidate leaves active generation unchanged; warm/cold keys agree | Native identity captures; alpha cutout/chunk fade/fog/lightmap parity; repeated valid/invalid reload memory plateau with frames in flight |
| G2 world graph | Producer/consumer/subresource hazard tests including same-layout hazards; no read/write alias; extent/format/lifetime checks; deterministic graph/resource plan | Axis/UV/depth ramps, translucency/hand depth labels, world/UI boundary, orientation/resize/background/screenshot; unchanged HUD pixels |
| G3 materials/families | Registry maps every implemented world family; typed missing-data rejection; normals/tangents/IDs/UVs/atlas/mips golden fixtures | Labeled moving entities/particles/weather/clouds/hand and all block faces, cutouts, animated textures; no gameplay/control/HUD change |
| G4 native lighting/shadow | Light-frustum caster selection and matrix tests; bounded light list; unsupported shadow settings rejected | Offscreen casters, foliage cutout, acne/peter-panning, sun movement, cave/night/underwater quality plus separate GPU/CPU cost |
| G5 PC frontend | Includes/macros/options/profiles/dimension fallback; alias/type tests; matrix/array varying locations; uniform offsets/strides and complete-pair interfaces; rejected features diagnostic | Original one-output diagnostic packs compared with desktop Iris, identical effective settings and captured state |
| G6 PC multipass/MRT | Noncontiguous outputs; 2-pass ping-pong; forced flips; clear=false history; integer/float and sampled/attachment format checks; depth snapshot scheduling | Frame-ID/color-target diagnostics, independent blending, shadow/depth matrices and temporal resets, validation errors absent where available |
| G7 Bedrock importer | Original tiny `.mcpack`/`.mcaddon`; behavior/world members excluded; known/unknown schemas, MER/MERS ties, normal/height conflict, constants, old/new lighting paths, biome/time precedence; deterministic reports | sRGB/data map separation, asymmetric normals, mips, water biome boundary, day seam/exposure, reload/atlas lifetime and measured approximation captures |
| G8 sustained profile | Budget enforcement and cache invalidation; no hidden mandatory effect deletion | Sustained fixed-route 60 FPS aspiration assessed via frame distributions, CPU/GPU times, memory and thermal drift separately; failure changes documented defaults, not compatibility labels |

Use the canonical project-owned corpus in [TESTING_STRATEGY.md](TESTING_STRATEGY.md): `PN-NativeIdentity`, `PN-NativeFailure`, `PN-ClipDepth`, `PN-WorldFamilies`, `PN-MaterialBasis`, `PN-ShadowCasters`, `PN-PC-OneTarget`, `PN-PingPong`, `PN-DepthSnapshots`, `PN-BedrockMaterials`, `PN-BiomeWater` and `PN-CostIsolation`. Unsupported-feature, MERS and archive-bound cases are variants inside those fixtures. These are proposed entries, not existing features. Keep v0.3 sample ZIPs as regression inputs with their current attribution, not as proof of complete shader-engine behavior.

External reference candidates are pinned MakeUp Ultra Fast at a low profile after G5, then BSL or Complementary at feature-appropriate profiles after G6. These exercise different semantics and can reveal blockers; none is marked compatible now. Record archive SHA-256, version, option values, licensing/download provenance and desktop Iris reference version before using one. Upstream Vitrail comparisons do not transfer to Android PrismaNative. Keep pack binaries outside the repository unless redistribution is authorized; never add Prizma Visuals proprietary source/assets. Bedrock official sample JSON can inform original fixtures with the applicable notices.

A rendering support claim requires the exact pack/profile to survive reference captures, world-family coverage checks, reload/recovery tests and Android device validation. Performance certification is separate: correct rendering can still exceed a profile's frame-time, memory or thermal budget.
