# PrismaNative Engine 0.3.1 M0 preview

Android-first Fabric shader engine workstream for Minecraft Java 1.21.11 and VulkanMod Android.

This build implements milestone M0 (reproducible build, legacy ZIP loader hardening, guarded ABI hook and ARM64 shaderc smoke tests). It is NOT a complete Iris/Vitrail shader engine or a Bedrock shader-pack converter. It still changes only the VulkanMod terrain shader sources for two native ZIP packs, without adding new rendering passes.

## Changes from v0.3
- A Mixin plugin checks ShaderLoadUtil's Java method bytecode signatures before allowing the experimental shader-source hook. Incompatible/missing ABI disables the hook. A signature match does not prove Vulkan driver compatibility.
- The native ZIP loader now rejects malformed config escapes, unsafe and duplicate ZIP entries, oversized data, malformed UTF-8, and invalid first-line GLSL version directives. Missing/bad packs keep stock shaders.
- Defines match VulkanMod's original line-injection semantics.
- Build uses Java 21, Gradle 9.2.1 and pinned Fabric Loom 1.14.10.
- ARM64 shaderc test compiles the existing two ZIP packs' vertex and fragment stages to SPIR-V and rejects broken GLSL.
- ABI fixture tests exercised the saved VulkanMod release and local recovery binaries, including mutated descriptors; 13 bounded ZIP/config scenarios passed.

## Test only in a disposable Minecraft instance

Put the new JAR in mods beside exactly one VulkanMod Android JAR. Put PrismaNative-Natural-v0.3.zip or PrismaNative-WarmTorch-v0.3.zip in shaderpacks. Create config/prismanative.properties:

    enabled=true
    pack=PrismaNative-Natural-v0.3.zip

Restart to switch. Missing config or enabled=false disables the effect. Remove only PrismaNative JAR or disable setting if the test fails. Back up your instance first. Do not also install the earlier PrismaMobile compositor during first tests.

## Build / tests

    ./gradlew build --offline --no-daemon --console=plain
    python3 samples/build_samples.py
    bash tests/test_native_pack_source.sh
    python3 tests/test_loader_negative_cases.py

Device-only ARM64 shaderc smoke:

    python3 tools/native_shader_smoke.py \
      --lib ~/Pad7Dev/source/VulkanMod-Android/linux/arm64/org/lwjgl/shaderc/libshaderc.so \
      --include-root ~/Pad7Dev/source/VulkanMod-Android/src/main/resources/assets/vulkanmod/shaders/include

The library and include source versions should match the actual VulkanMod JAR under test.

## Unverified / not implemented

No real in-game Minecraft test of this 0.3.1 build, no Vulkan graphics-pipeline execution/synchronization test and no measured visual output, FPS or thermals. There is no transactional pipeline activation, full SPIR-V reflection, render graph, Iris-style UI, PC shader translator, Bedrock adapter or dynamic shadow/torch lighting. An invalid user-written GLSL stage could still fail later during VulkanMod compilation. These are planned follow-on milestones; the current native ZIP effects adjust colour using existing Minecraft block-light and skylight data.

See the reviewed M0-M9 architecture and roadmap in the repository docs.
