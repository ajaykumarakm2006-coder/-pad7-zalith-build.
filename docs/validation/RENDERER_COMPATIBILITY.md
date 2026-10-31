# VulkanMod Android compatibility — PrismaNative 0.4.1-alpha

This continues the existing native engine and commit `6915b1e`'s SurfaceRecovery
compatibility work. It does not introduce an OpenGL backend or replace VulkanMod.
Runtime acceptance means a recognized full JAR hash plus verified Java entry points
and allocation-field types. It is **not Android GPU certification**.

## Audited binaries

| Variant | Full SHA-256 |
| --- | --- |
| Endiq `Vul`, 0.6.8 / MC 1.21.11 | `36d926a3ad8653504662dbde3f1599d2e52e5a83227c9e7b6110c39e06b73977` |
| Pad7 SurfaceRecovery Fixed2 | `9762ef533da4f795084b29d178ad6ba5d45c3866848787621b43b73766d62738` |
| Before-Beryl SurfaceRecovery | `297b4eb7d5ed3b6cc10befd09f37380272a883e6d15824da89333d126aa20bb4` |
| Saved SurfaceRecoveryFix | `5514c7c23f98874c48f11162f2f9124bd3386bf555017da6d6a7457ffb1ab9f1` |
| Source-built Pad7 recovery retry8 | `429fff6eb65969c4a30bda97f58f8604472afea904f96c6ff457f8a115edf171` |

A second file called `builds/VulkanMod-Pad7-Recovery-Retry8.jar` has hash
`e79769694bee1fc163db2329c8eb06c8db9f9cd30dfa8232fe13d7465487d5da` and is **not**
accepted. Names and version labels cannot establish binary identity. The source-built
accepted file is saved separately under `source/VulkanMod-Android/build/libs/`.
No renderer file or its existing dirty worktree was modified during this task.

## Evidence and actual code changes

`VulkanModAbi` now validates fields used by construction-failure cleanup:
Pipeline's registry/layout handles, GraphicsPipeline's variant map/module handles,
and DescriptorSets' descriptor pool/dynamic offsets. A missing field, wrong type,
changed static/instance shape or malformed class rejects the integration before
reflective/native cleanup can run. The exact JAR hash gate remains mandatory.

`tools/export_renderer_snapshots.py` exported five snapshots from the existing
Android audit's actual JARs, recomputing each full-file hash. The checked-in fixture
contains 36 deduplicated class/shader entries, 150634 bytes compressed. Per-entry
hashes are checked before tests. No Minecraft classes or native libraries are in
these fixtures. They are test resources, excluded from the distributed mod JAR.
See `shader-engine/src/test/resources/backend/README.md` for provenance/limitations.

The parameterized bytecode tests establish, for all five renderers:

- Every required method and every configured backend Mixin injection/redirect site
  exists with the inspected descriptor; all unwind fields have the expected shape.
- GraphicsPipeline, DescriptorSets, PipelineState, MemoryManager, WorldRenderer,
  CustomVertexFormat and ShaderLoadUtil match the baseline class bytes exactly.
- Pipeline method bodies, the native-SPIR-V builder operations, and Renderer
  begin/end/submit/reset methods match after discarding debug information.
- PipelineConfigs' uniform/sampler setup agrees. Its known early-Z path case
  correction is the sole normalized instruction constant.
- Both allowlisted native-pack includes (`light.glsl`, `fog.glsl`) match exactly.
  Therefore the existing sample compiler/ABI tests exercise the same include inputs.

Retry8 adds legacy shader-source-map overloads and surface recovery changes. Those
source-map operations are bypassed by PrismaNative's precompiled SPIR-V path; its
used builder operations and allocation code pass the comparisons above. This is
why retry8 can now enter the experimental registry instead of merely trusting its
unchanged version string. The earlier three reviewed variants remain supported.

## Preserving renderer behavior

The three SurfaceRecovery variants have modified stock terrain GLSL (PrismaLite
and, in two variants, separate lightmap handling). PrismaNative still lets their
original PipelineManager create its stock shaders. Disable returns that exact stock
pipeline; failed candidate loading retains the previous valid/stock generation.
When a native pack is enabled, it supplies the terrain program. The distributed
Identity pack is based on **upstream** terrain source, so pixel equality against a
modified SurfaceRecovery stock shader is not expected. Do not stack both shader
programs or remove the renderer's own includes to make an identity comparison.

## Validation and remaining gates

The Java 21 / Gradle 9.2.1 clean build passes **69 JUnit tests**, including 13 new
fixture/semantic/negative-field checks and the retained native shaderc tests.
The unchanged four sample packs retain the prior Android 16 ARM64 C-ABI compiler
and independent SPIR-V validation evidence in M0-M1.md. They are not newly claimed
as rendered or profiled on each variant.

The device was reachable through Termux, but no ADB device was attached. The saved
JARs and audit were inspectable; the currently selected live Zalith profile could
not be independently established. No game was launched and no profile/world was
changed. Selection UI, actual Mixin transforms, shaderc JNI, solid/cutout/translucent
images, reload memory/fences, surface loss/resume, FPS and thermal stability remain
Android GPU validation tasks. Surface-recovery code itself is owned by the renderer;
this compatibility update does not certify or alter that recovery mechanism.

PrismaNative still implements native terrain programs only. PC/OptiFine/Iris packs,
Bedrock conversion, full-family render graph, shadows and real water reflections
remain future milestones. Unsupported renderer binaries safely retain stock mode.
