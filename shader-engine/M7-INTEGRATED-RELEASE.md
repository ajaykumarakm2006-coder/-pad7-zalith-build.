# PrismaNative M7 — one integrated release, not four user installs

Branch: `pad7/prismanative-m7-integrated-renderer`.
Baseline: verified M6 commit `3445a9a7b708ef908d651f482ae8cf8992a3c178`.

## Release contract
- Exactly one M7 engine JAR and one M7 shaderpack ZIP for the user.
- One final Android test round, after internal CI stages and shader validation.
- Retain M6 as an immediate rollback.
- Never change gameplay, server protocol, fluid mechanics, controls or HUD.
- Features are independently guarded; a failed optional pass must not crash
  the world renderer or silently pretend to be active.
- Report unsupported and not-yet-implemented features explicitly.

## Planned integrated passes and dependencies
1. Shared world-space solar/environment state (time, dimension, weather);
   correct vanilla lightmap before adding direct sunlight.
2. Water/ice material and depth-order correctness, camera submersion,
   water absorption and caustic sampling.
3. Separate low-resolution soft cloud layers, retaining stock fallback.
4. Quarter-resolution occlusion-aware sun shafts and underwater scattering.
5. Verified selective bloom, bounded dynamic-light buffer.
6. Vulkan shadow-depth image and terrain caster pass; time-aware sampling.
7. Depth-aware selective SSR with sky fallback; transparent surface exclusions.
8. Frame-timing diagnostics, performance budgets and integrated regression.

## Required engineering gates
- Correct backend VulkanMod artifact SHA/ABI; no unknown JAR bypass.
- Descriptor and render-pass lifetime verified, including swapchain recreation.
- Sky, terrain, clouds and post-process compile with shaderc and validate SPIR-V.
- No under-ice duplicate reflections; no daylight amplification at night.
- Compare equal views at equal settings, GPU/CPU frame times and thermal state.
- Real cast shadows, SSR, volumetric clouds and dynamic lights must never be
  labeled complete merely because a placeholder shader or config exists.

## Progress
- [x] Single M7 branch created from M6.
- [x] Shared immutable CPU-side solar environment data model and tests.
- [ ] Hook Minecraft dimension/time/weather state to GPU uniform.
- [ ] Water/ice correction and underwater rendering.
- [ ] New soft cloud rendering geometry and shaders.
- [ ] Occlusion-aware sun shafts.
- [ ] Verified dynamic lights, shadow-depth pass, selective SSR.
- [ ] Final integrated CI artifact and on-device acceptance.
