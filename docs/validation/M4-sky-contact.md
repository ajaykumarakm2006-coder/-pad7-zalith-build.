# M4 feature validation

Source branch: `pad7/prismanative-m4-sky-contact`.

**Sky:** adds custom shader GLSL for the already-existing real Minecraft
`core/sky` disc, opt-in through a pack file with restart. The selected
fragment source is fed into VulkanMod's existing SPIR-V compilation process.
Original sky uniforms and draw topology are reused. It is not a new skybox
render target or multi-pass atmosphere.

**Contact shadow:** fixed direction and maximum 6 block queries at terrain
rebuild, not a moving Vulkan shadow map. Emits short-range darkening for
occluded block faces; no gameplay raycasts are added.

**Safety:** original VulkanMod JAR is unchanged; source hook targets one
specific sky shader and has a strict source contract. The renderer hash
and bytecode ABI gate remain active. Invalid sky source falls back to stock.

**Test:** static shader contract and unit tests, Gradle Fabric + JUnit, shaderc
SPIR-V compilation and independent spirv-val. Test two conditions on hardware:
(1) restart with M4 pack selected and look for atmosphere log and visual
sky difference, (2) rebuild chunk near stone overhang and look for shadow
darkening while water and glass render independently. Never treat code/test
completion alone as successful GPU output. Surface recovery may still be needed.
