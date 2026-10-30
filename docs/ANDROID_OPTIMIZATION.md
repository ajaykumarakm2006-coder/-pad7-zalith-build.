# Android rendering and performance design

Status: architecture proposal, 2026-10-30. Read-only Termux inspection identified saved renderer artifacts (see [ARCHITECTURE.md](ARCHITECTURE.md)); the live selected profile/native set remains unverified. No Pad 7 GPU capture, thermal trace, rendering correctness result or measured FPS is available from this audit. Every numerical quality limit and controller threshold below is an experiment parameter, not a device capability or performance claim. The goal is sustained 60 FPS at practical settings; the acceptance result may require a lower resolution, less expensive effects or a lower frame-rate target.

## Source baseline and initial constraints

Target: Xiaomi Pad 7, Android 16, non-root ZalithLauncher2, Java 21/ARM64, Minecraft Java 1.21.11/Fabric and a pinned VulkanMod Android 0.6.8 artifact. Start M0 by recording the actual GPU/driver identifiers, Vulkan API version, enabled device extensions/features, display and internal pixel dimensions, launcher/native-runtime versions and JAR hashes. Product name and Vulkan version alone do not establish supported formats, timestamp queries, thermal telemetry or frame time.

The relevant inspected source is [Endiq-jar/VulkanMod-Android at `6339b8928c67707816360690460202a1122d0a25`](https://github.com/Endiq-jar/VulkanMod-Android/tree/6339b8928c67707816360690460202a1122d0a25). Its public `Vul` release points to `a43c82539b07ce52f98b172c1d0eb3aea31bac4d`, so the source and installed binary must be matched. The sources use Java 21/LWJGL 3.3.3. They are an integration baseline, not a stable shader-extension API.

Source findings directly constrain the design:

- [`Vulkan.java`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/Vulkan.java) always enables its dynamic-rendering path. Query the renderer's already enabled features; PrismaNative cannot independently enable a feature after logical-device creation. Do not assume synchronization2, timeline semaphores, descriptor indexing, independent blending, FP16 arithmetic or compute effects.
- [`Framebuffer`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/framebuffer/Framebuffer.java), `RenderPass` and `GraphicsPipeline` currently support one color attachment. Native forward rendering can progress before the separate M7 MRT extension. Multiple color outputs must not be emulated by redrawing the entire scene per attachment.
- [`COMPRESSED_TERRAIN`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/render/vertex/CustomVertexFormat.java) uses 16 bytes per vertex and supplies no normal, tangent or material ID. Adding 8 bytes per vertex increases raw terrain vertex storage/upload payload by 50%; adding 16 doubles it. Actual draw-time cost depends on cache behavior. Measure before selecting an enlarged format or an indexed sidecar stream.
- The stock [`terrain.fsh`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/resources/assets/vulkanmod/shaders/basic/terrain/terrain.fsh) already has an RGSS option with eight `textureLod` samples plus a nearest sample. Measure this baseline separately; a new material texture is not the only texture cost.

## Rendering work to optimize first

The native preset should start with an optional sun-shadow pass, one forward world sequence containing sky/opaque/cutout/translucent/weather draws, and one final world resolve/tone-map/upscale pass only when offscreen rendering is required. Draw the existing HUD and menus at their original resolution after world composition. This describes logical work; it does not authorize replacing VulkanMod's renderer or adding a second copy of its world rendering. Confirm the world/UI boundary in M2 before scaling anything.

Fuse exposure, tone mapping, output encoding and upscale into that final stage where their ordering permits. Keep simple analytic sky, fog and material lighting in the relevant scene programs. A world target can remain bound across compatible world families; unnecessary breaks can force attachment store/load traffic. Dynamic rendering does not automatically retain tile contents across arbitrary separate rendering instances.

Do not introduce a depth prepass, full normal buffer, temporal history, scene-color copy, bloom chain or reflection pass without an identified consumer and an A/B cost measurement. A depth prepass can help severe overdraw, but it repeats geometry and vertex work; it is a measured alternative, not a mobile default. Preserve cutout, blending and depth semantics when reducing work. A sky approximation for water reflection must be labeled as such; it does not reflect nearby objects.

Native profiles may choose cheaper algorithms. A translated PC pack may have prescribed target formats, feedback history, pass dependencies and output meanings. Preserve those semantics or reject/report an unsupported configuration; never silently delete a required pass to meet a budget.

## Resource and bandwidth accounting

Use the actual `VkMemoryRequirements`/allocator allocation sizes in telemetry. The following arithmetic uses an illustrative **1600×1000 world target**, 1,600,000 pixels, without asserting any physical display resolution or supported format. `MiB` means 1,048,576 bytes; bandwidth examples use decimal GB/s. These are uncompressed image payload estimates, excluding alignment, metadata, mipmaps, texture assets, meshes, native compiler memory, staging and driver allocations.

| Resource proposal | Bytes/pixel | Payload per image | Reason to allocate |
| --- | ---: | ---: | --- |
| RGBA8 world color | 4 | 6.10 MiB | LDR/identity path if chosen color convention permits |
| RGBA16F world color | 8 | 12.21 MiB | HDR lighting before final tone mapping; require queried format support |
| D32 scene depth | 4 | 6.10 MiB | Depth test and later sampling if needed; actual chosen depth format may differ |
| RGBA16F opaque-color copy | 8 | 12.21 MiB | Only for a real refraction/reflection consumer |
| Half-resolution RGBA16F effect, 800×500 | 8 | 3.05 MiB | One SSR/AO intermediate where algorithm permits |
| Quarter-resolution RGBA16F effect, 400×250 | 8 | 0.76 MiB | Quarter in each dimension: one sixteenth of full pixel count |
| One 1024² D16 / D32 shadow map | 2 / 4 | 2.00 / 4.00 MiB | Choose only from supported depth formats and filtering paths |

At this resolution, one HDR world-color/depth set is **18.31 MiB**. An HDR color plus two RGBA8 G-buffer targets plus D32 depth is **30.52 MiB** before history, shadows and effects. The second design is not the default native path.

Read `N = Renderer.getFramesNum()`; do not hardcode double buffering. The conservative initial policy gives each frame slot its own mutable world targets, uniform ring slice, descriptor arena and query range. Thus N=3 costs **54.93 MiB** for three HDR color/depth sets, versus **91.55 MiB** for the example G-buffer sets. N=3 is an example, not a promised runtime value. Three frame-local 1024² D32 shadow maps add 12 MiB if that ownership policy is selected. A candidate replacement generation can temporarily double the affected target allocation: three old plus three new color/depth sets total 109.86 MiB. Track that peak before accepting a resolution change or reload.

The accounting identity is:

```text
Prisma live allocation = immutable shared assets
                      + N × (frame-local images + buffers + descriptor/query allocations)
                      + explicitly counted temporal history
                      + live upload/readback staging
                      + candidate generation
                      + retired generations awaiting completion
```

Renderer-owned swapchain/depth/atlas resources are not new Prisma allocations, but still count in total process/GPU memory. Distinguish allocated bytes from estimated resident/budget bytes and Java heap from native/driver memory. If `VK_EXT_memory_budget` is absent or not enabled, show allocation totals and mark actual budget unknown. Shared-memory Android GPU allocations and process PSS are different measurements; do not add them as if independent physical pools.

History is an explicit graph resource, not automatically `N` copies. Two ping-pong full HDR histories would add 24.41 MiB **only if** queue-order/barrier dependencies prove reuse safe across all in-flight frames. Otherwise version it according to the proven schedule and report the actual count. Frame-local scratch can also eventually be shared on a single queue with complete dependencies, trading less memory for serialization. Start with the simpler conservative policy and optimize from a validation trace.

An idealized same-size HDR forward/composite example stores color+depth `(8+4)×1.6M = 19.2 MB`, reads HDR color `12.8 MB`, and writes RGBA8 output `6.4 MB`: **38.4 MB/frame**, or **2.304 GB/s at 60 FPS**. An extra full-size HDR read/write pass adds **25.6 MB/frame**, or **1.536 GB/s** nominal payload; an explicit HDR scene-color copy can incur a comparable read+write payload and another allocation. Physical DRAM traffic can differ substantially due to tile memory, compression, caches, pass loads, sampling and overdraw. These figures explain why extra passes deserve measurement; they are neither hardware bandwidth measurements nor complete bounds.

Use attachment `LOAD` only when preserving earlier contents and `STORE` only when a later consumer needs the result. Sampled scene depth cannot be discarded after the world pass. Do not allocate memoryless/lazily allocated images for resources that must be sampled later. Check attachment/sampling/filtering/blending format feature combinations; `D16`, `D32`, HDR formats and linear depth filtering are alternatives to query, not universal assumptions.

## Allocation, descriptors and synchronization

Keep VulkanMod's device, graphics queue, command buffer recording and presentation ownership. A second renderer/device would add copies, synchronization and recovery problems. Begin with no async-compute queue. Query and preserve the renderer's layout/state authority rather than maintaining a contradictory image-layout cache.

Build graph resources once per size/format/quality generation. Reuse transient resources only when lifetime intervals do not overlap and format/usage/size requirements agree. Reusing a complete image object is a safer first optimization than aliasing VkDeviceMemory between images. Never alias an externally owned Minecraft target or a temporal history still read by another frame. Bound the number of active/candidate/retired generations; if the memory budget cannot fit a candidate, postpone or use a safe drained transition instead of repeated allocation retries.

Use persistently mapped, appropriately aligned per-frame uniform buffers. Honor `minUniformBufferOffsetAlignment`, noncoherent atom size and flush requirements; do not infer coherence from Android's unified memory. Separate frequently updated frame/draw values from immutable pack/material tables. Batch texture uploads and retire staging buffers after completion. Avoid `ByteBuffer`/native-struct allocation, ZIP reads, reflection, JSON parsing and texture decoding in draw loops.

Cache descriptor layouts by reflected ABI and allocate descriptor sets from per-frame arenas or a bounded persistent material pool. Reset/update a frame arena only after its completion fence. Do not modify descriptors still used by pending draws unless the exact required update-after-bind features were enabled, which this design does not assume. Reuse stable material/atlas sets and buffer ranges; avoid allocating a descriptor set for every block or particle. Record descriptor count/high-water marks and pool growth to detect leaks.

[`Renderer.beginFrame`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/Renderer.java#L234) waits a frame fence before `MemoryManager.initFrame`; its `addFrameOp` mechanism can retire resources when the adapter proves the last-use generation. `GraphicsPipeline.cleanUp()` is immediate destruction and must not be called while old command buffers reference it. A reload commits a complete candidate generation at a safe boundary, then retires the old generation after all references complete. Test N=2 and N=3 if supported.

The graph tracks image subresources, producer/consumer stage and access masks, layout, and last use. A write/read hazard still needs synchronization when the image layout remains the same. VulkanMod's current [`VulkanImage.transitionImageLayout`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/texture/VulkanImage.java#L299) returns early for equal layouts and has a narrow stage table; it is not a complete graph barrier planner. Cover color-to-sampling, depth-write-to-sampling, transfer-to-sampling and temporal feedback explicitly. Use supported legacy barriers initially; do not assume synchronization2. Avoid `vkDeviceWaitIdle`, queue idle, blocking readback or a CPU fence wait after each effect. A device/driver crash cannot be recovered by a Java catch block; retain next-launch stock-renderer recovery.

## Compilation and pipeline caching

Perform bounded archive loading, preprocessing, translation and SPIR-V preparation off the draw loop. Initially serialize compilation: the inspected shaderc wrapper has static mutable compiler/options/include state. Create Vulkan objects on the designated renderer thread and synchronize use of the renderer's shared VkPipelineCache. Limit queued compile jobs and candidate memory; cancellation must release native results/callback allocations.

[`SpirvCompiler`](https://github.com/Endiq-jar/VulkanMod-Android/blob/6339b8928c67707816360690460202a1122d0a25/src/main/java/net/vulkanmod/vulkan/shader/SpirvCompiler.java) needs specific fixes or isolation before sustained reload use: its include result/source are returned from a closed MemoryStack scope, result release is commented out, failed results are not released before throwing, and the target-environment call supplies a version constant in the target slot. M0/M1 must establish the actual artifact behavior with native tests. A cache reduces recompilation frequency; it does not repair unsafe ownership. Android shaderc/VMA binaries exist in the upstream tree; Android SPIRV-Cross loading must be verified separately.

Use two distinct disk caches with bounded size, atomic writes, corruption detection and cache-miss fallback:

| Cache | Required key/invalidation data |
| --- | --- |
| Translated GLSL/SPIR-V | Pack content hash including all transitive includes, program/stage, option/profile defines, translator version, compiler build/options, target Vulkan/SPIR-V features and Prisma ABI version |
| Vulkan pipeline data | Device/vendor ID, driver version, Vulkan pipeline-cache UUID/header, relevant renderer/engine ABI, shader and specialization hashes, vertex format, target/depth formats, sample count and complete fixed-function state |

VulkanMod has an in-memory pipeline cache; the inspected code does not establish persistent cache loading/saving. Do not promise a warm launch until measured. Bad or incompatible disk data must be discarded safely. Prewarm known terrain/cutout/translucent variants while keeping the original renderer active: shader-module creation alone does not prove lazy graphics pipeline creation will succeed. Built-in SPIR-V may shorten startup after validation; user shader options still need compilation. Record cold/warm compile time and native memory growth independently from steady-frame timing.

## Selective quality scaling

Prioritize changes by measured bottleneck. Lower internal resolution primarily helps pixel shading and bandwidth; it will not fix CPU chunk builds, draw submission, shadow-caster geometry or a shader compiler pause. Keep simulation, movement, input, HUD and Minecraft world data unchanged.

- **Shadows:** independently limit caster distance and map size. Snap light projection for stability and preserve alpha-tested foliage. Use a small PCF kernel first; test depth compare support/precision and bias. Cache static shadow work only when sun motion, camera/cascade changes and scene invalidation are correct. Fewer cascades reduce passes but increase coverage/precision tradeoffs.
- **Water:** start with analytic sky reflection and bounded sun highlights. Add scene-depth absorption only with proven depth conventions. Opaque refraction needs a real scene-color source; optional SSR uses a bounded ray/sample budget, reduced-resolution buffer and explicit edge/disocclusion fallback. Do not report SSR quality when the path is disabled.
- **Lights:** preserve vanilla lightmap as the baseline. Optional visual light lists use cached emitters and bounded selection, with provisional limits of 4/8 in Balanced/Quality. Measure selection and per-fragment cost. Avoid scanning all blocks/entities each frame, and reject or document light leaking rather than changing world lighting/gameplay. Material emission alone is not illumination of nearby geometry.
- **AO/bloom:** keep off initially. If measured useful, use half-resolution AO or quarter-resolution bloom, share downsample work where inputs agree, and measure both added stores and upsample quality. Temporal reconstruction adds history, motion information and ghosting risk; defer it until these semantics exist.
- **Materials:** load PBR resources only for supported material paths, generate mipmaps with correct channel semantics, cap decoded image size and total pack memory, and avoid atlas bleed. Dropping texture detail is an explicit user/profile choice. Do not reinterpret roughness as color or apply sRGB conversion to data channels.
- **CPU:** preserve VulkanMod's section batching/indirect paths and chunk workers. Avoid per-block callbacks and per-draw AST work. Introduce material/program classification during mesh/resource preparation, cache stable draw routing, and profile any larger vertex stream separately. Keep worker counts bounded so shader compilation does not starve chunk building or render submission on the mobile CPU.

The initial [preset proposals](PRIZMA_VISUAL_PRESET.md) use distinct working resolutions and feature choices. Those are test candidates. Quality cannot be judged by frame rate alone; report resolution, shadows, water method and material path beside every result.

## Dynamic-resolution controller proposal

This controller is for the native preset and packs that explicitly permit target resizing. PC packs with absolute-size targets, fixed noise grids or temporal history require declared scaling behavior. Resize only the world targets; final output and GUI stay at the original display size.

Start with a user-selected base world size, with scale `s` between 0.60 and 1.00. Show actual internal width/height as well as percentage. Quantize target dimensions to a small allocation-friendly increment, for example 8 pixels, while keeping displayed aspect and projection correct; log any aspect rounding. This range and increment are provisional.

For a 60 FPS experiment, use 16.67 ms presented-frame duration as the end-to-end goal. A provisional GPU target is 13 ms to leave variation/presentation headroom; a provisional CPU render-work target is 8 ms excluding waits. CPU and GPU overlap, so do not add them as if sequential. Record present/fence waits separately.

An initial hysteresis policy, to be tuned on traces:

1. Read completed-frame GPU intervals without blocking. Retain frame/generation IDs and valid sample timestamps. Collect half-second windows plus a slowly varying mean; annotate shader compilation, world loads, resize and background transitions separately.
2. If two consecutive valid windows have GPU p95 above 15 ms, reduce scale by 0.05, no more often than once every 2 seconds. If only CPU work is over budget and GPU is comfortably below target, hold resolution and surface the CPU bottleneck.
3. Raise scale by 0.025 only after at least 10 seconds with GPU p95 below 11 ms, no adverse thermal signal, and no recent reload/resize. Clamp to the user's chosen ceiling. Missing/old GPU results do not count as idle headroom.
4. Where thermal telemetry works, an adverse status can lower the native quality ceiling and suppress upscaling before frame-time collapse. Require a longer cool period, provisionally 30 seconds, before restoring the ceiling. Do not interpret a thermal status code as a measured temperature.
5. At a safe boundary build at most one replacement target generation, commit it, invalidate/reinitialize resolution-dependent history, and retire old targets after completion. Do not allocate every scale level in advance or resize every frame. Bound peak memory using the formula above.
6. If the floor still misses budget, report unmet target and offer a known lower-cost profile; do not keep shrinking silently, skip simulation frames or alter controls. If timestamp queries are unavailable, use a conservative fixed resolution first. An optional CPU-observed frame-time controller must be labeled unable to distinguish GPU load from presentation/scheduler stalls.

This step policy is intentionally simple. A pixel-cost model such as `GPU(s) = fixed + pixelCost × s²` can later improve adaptation only after measurements establish its fit. Shadow passes and geometry costs belong to the fixed term and may dominate; square-root scaling of total frame time would overpromise.

## Measurement without root

Collect CPU wall-clock intervals with a monotonic clock around render preparation, command recording and compile work, plus GC events, chunk-build time, queue/fence/present waits and total presented-frame spacing. Use rolling summaries and buffered logs; logging every draw to disk can become the bottleneck. A process RSS/PSS sample, if readable, is not GPU memory usage.

GPU timing uses timestamp queries only when the **selected queue family's `timestampValidBits` is nonzero** and required timestamp stages are supported. Convert ticks with `timestampPeriod`; compute deltas modulo the valid-bit width and reject ambiguous wrap intervals. Use `VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT` and read completed frame slots without `WAIT_BIT`. Reset/reuse a range only after its prior commands have completed; generation IDs prevent stale availability from being mistaken for a new frame. A frame ring or delayed samples avoid CPU/GPU synchronization. The [Vulkan query specification](https://github.com/KhronosGroup/Vulkan-Docs/blob/main/chapters/queries.adoc) defines these limitations.

First measure whole-world and total submitted GPU intervals. Finer markers are diagnostic and can perturb scheduling; tile-based rendering can defer work, so a marker around a draw group is not necessarily an isolated physical GPU cost. Report the timestamp stage convention and total frame interval, and compare complete A/B runs. Timestamp results exclude CPU preparation, compositor/presentation waits and often other queue work. Pipeline statistics/performance counters require additional enabled features/extensions and may be unavailable. Uncalibrated CPU/GPU clocks cannot be directly subtracted to derive latency.

Android [PowerManager thermal status/headroom APIs](https://developer.android.com/reference/android/os/PowerManager) are public and do not require root. However this mod runs on Java 21 in a launcher runtime, not as an ordinary Android-framework application: an Android `Context`, framework classes and ART access are not automatically available. Do not directly add an Android Java dependency and assume those calls work. Define an optional telemetry provider: either an already supported launcher bridge, or a small Android NDK/JNI component using the public [thermal API](https://developer.android.com/ndk/reference/group/thermal), with platform-version/symbol checks and explicit unavailable/error handling. The latter needs a tested Android build and linker/runtime setup. No launcher modification is part of this milestone.

If a provider exists, use thermal callbacks or low-frequency polling; headroom sampling around once per second or slower is sufficient and overpolling may produce NaN. Keep units/status explicit: framework thermal status is severity, thermal headroom is normalized thermal-envelope use, and battery temperature is not GPU junction temperature. Do not scrape restricted sysfs, hidden services or vendor counters, disable thermal protection, change clocks or require root. Missing telemetry is a reported limitation, not a zero-temperature reading.

[Perfetto](https://perfetto.dev/docs/) can help inspect scheduling, frame pacing and supported system trace sources through permitted debugging paths. [Android GPU Inspector](https://developer.android.com/agi) and RenderDoc captures depend on GPU/driver support, the actual launcher process, debuggable/profileable configuration, capture layers and available tools. A release launcher may not expose required hooks or counters; no universal non-root capture availability is claimed. Keep in-process CPU/GPU measurements sufficient for baseline validation, and record external-tool availability separately. Run validation layers only where the loader/profile permits them, with a separate performance run because validation changes costs.

## Sustained evaluation and release gates

Use a disposable copy of a representative test world and fixed camera routes, with no world edits by PrismaNative. Record renderer/JAR/native/driver hashes, graphics settings, actual pixels, render/simulation distances, scene/time/weather, brightness, device display mode, battery level, charging state, ambient conditions, power mode and refresh rate. Warm caches separately from cold startup. Compare stock VulkanMod, v0.3 identity/sample behavior, then each new effect on/off at identical settings.

For each profile run at least 20–30 minutes after a stated warm-up, repeat runs, and retain time series instead of only an average. Include dense forest cutouts, village/entities, rain, water/translucency, caves and rapid traversal/chunk building. Background/resume, orientation/resize, shader reload/failure and swapchain recreation are correctness/stability cases, measured separately from normal steady rendering.

Report independent results:

| Dimension | Required evidence |
| --- | --- |
| Rendering quality | Matched lossless captures, alpha/depth/fog correctness, shadow stability, water artifacts, cave/night readability; reference-comparison limits in the preset document |
| GPU | Total and world GPU p50/p95/p99, optional pass intervals and query availability; per-effect deltas, internal resolution and sustained drift |
| CPU | Render-work p50/p95/p99, waits/GC/chunk/compile stutters and presented-frame spacing, without attributing every wait to GPU |
| Memory | Per-resource allocations, N, active/candidate/retired generations, staging/compiler/descriptor high-water marks, process/native observations and unavailable budget data |
| Thermals | Severity/headroom and source if available, charging/ambient state, frame-time trend, time to throttling or explicit unavailable result |

The aspirational 60 FPS claim needs sustained frame pacing near 16.67 ms, an agreed tail-latency threshold and acceptable visual quality. Average 60 FPS during the first minute is insufficient. Before declaring a profile supported, require stable allocation counts after repeated valid/invalid reloads, correct old-generation retirement, no growing native compiler memory, no rendering corruption after lifecycle events, and a reproducible device report. A successful Gradle build or host software-Vulkan test cannot establish these outcomes.

Milestone evidence ownership: M0 certifies artifact/native/capability collection; M1 measures compilation/reload ownership; M2 proves graph lifetimes, world/UI separation and timing; M3 measures extra vertex/material and world-family costs; M4 measures shadows/built-in effects; M5 exposes diagnostics and bounded management behavior; M6/M7 report PC translation/graph costs without semantic shortcuts; M8 reports imported-material overhead and approximation; M9 selects profiles only from sustained device evidence. Proposed implementation components are performance/metrics, VulkanMod adapter, compiler/cache, resource/descriptor manager and render-graph scheduler within `shader-engine/`; none is implemented by this document.
