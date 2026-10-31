# M2 first nonterrain renderer family: native clouds

Implemented 2026-10-31 in branch `pad7/prismanative-m2-cloud-pipeline`.

## What actually changed
1. Native pack ZIP parser supports optional cloud vertex/fragment stages and
   enforces pairwise presence, UTF-8, bounded source, safe archive paths.
2. Shaderc compilation, cached family-specific SPIR-V, and strict clouds UBO
   / POSITION_COLOR / stage-interface reflection.
3. A native VulkanMod cloud graphics pipeline built from the renderer's own
   `basic/clouds/clouds.json`, staged transactionally with terrain.
4. Two clouds VBO draws are intercepted immediately before bind, avoiding
   unnecessary changes to the global Vulkan renderer, menus or UI.
5. Cloud candidate rejection returns to stock safely; resource retirement uses
   the existing frame-slot-lifecycle machinery.

## What is not implemented
Sky dome/background replacement, cloud volumetrics, sun shadow maps,
water-specific draws, optical reflections/refraction, advanced render graph.
Cloudscape is a first integration test, not a complete shader.

## Validation gates
CI Gradle build and JUnit tests; `ShadercSmokeTest` compiles all five sample
native packs including the new terrain+cloud shader pack. Independent
`spirv-val` runs against both cloud SPIR-V modules; pinned Mixin bytecode
test proves two existing cloud VBO.bind invocations match the hook.
All of those still fall short of confirming an actual Android GPU frame.
In-game results on the Pad 7 must be reported separately.

## Safety
The engine only writes to its own `config/prismanative` files.
No original or modified VulkanMod binary is edited. SurfaceRecovery allowlist
remains exact-hash and the ABI gate checks relevant cloud method signatures.

## Instrumentation
The native cloud VBO-bind hook records `cloudVboBindSelections` in
`config/prismanative/environment-report.json` and reports its first
successful pipeline selection in the game menu. No screenshots or Vulkan
GPU validation are implied by the marker.
