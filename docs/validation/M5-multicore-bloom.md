# M5 source and validation plan

The M5 base is the last passing M4 revision; no prior renderer JAR is edited.

**CPU work split**: bounded worker threads own ZIP file IO/validation, include
resolution, shaderc and SPIR-V cache; renderer owns GPU object allocation,
descriptor bindings, frame-pass submission, preflight and retirement.

**Bloom render graph**: mobile native post-chain
`assets/prismanative/post_effect/mobile_bloom.json`:
1. Bright-pass from Minecraft's main world target to 800x534 A.
2. Gaussian X from A to 800x534 B.
3. Gaussian Y from B to A.
4. Scene + glow -> full-size temporary composite.
5. Original pipeline blit composite to main.
No GUI or touchscreen pixels are in the input. The low-res buffer is fixed
aspect ratio for the Pad7, not a dynamic output-size query; its aspect will
not suit all devices.

**Automated acceptance**:
- Java/Fabric and original VulkanMod ABI tests; no hash bypass.
- CpuWorkScheduler queue bounds, cancellation-safe completion and worker
  isolation tests.
- JSON render-graph asset tests.
- Compile all three bloom GLSL programs to SPIR-V with shaderc using
  VulkanMod's auto binding/location behavior, and pass independent
  `spirv-val --target-env vulkan1.2`.
- Compile M5 terrain/cloud shaders and sky patch unit tests.

**Not validated without tablet screenshots and logs**: the post-graph's
Vulkan driver behavior, graphical bloom output, interaction with other mods,
frame times, heat, water translucency or all-core utilization.

**Unfinished**: true GPU shadow-depth rendering, accurate water
scene reflections/refraction, dynamic emissive illumination. These are
explicitly excluded from M5 rather than replaced with color tricks.
