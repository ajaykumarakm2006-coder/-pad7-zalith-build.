# PrismaNative Engine 0.4.1-alpha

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
`PrismaNativeEngine-0.4.1-alpha.jar`; keep exactly one VulkanMod renderer.
The adapter accepts five exact, statically audited VulkanMod Android builds:

| Renderer | SHA-256 prefix (full hashes in the compatibility report) |
| --- | --- |
| Official Endiq `Vul` 0.6.8 / 1.21.11 | `36d926a3ad86` |
| Pad7 SurfaceRecovery Fixed2 | `9762ef533da4` |
| Before-Beryl SurfaceRecovery | `297b4eb7d5ed` |
| Saved SurfaceRecoveryFix | `5514c7c23f98` |
| Source-built Pad7 recovery retry8 | `429fff6eb659` |

[Renderer compatibility evidence](../docs/validation/RENDERER_COMPATIBILITY.md)
records the exact binaries and tests. Different files sharing a retry/version name
remain unsupported: for example, the separately staged retry8 file has a different
hash. Unknown JARs disable PrismaNative hooks. No renderer, launcher profile or
world is overwritten by PrismaNative.

SurfaceRecovery variants can include their own terrain lighting. Disable returns
the installed renderer's original pipeline with those effects intact. Identity-v0.4
is an **upstream-source** baseline and may look different from a modified renderer's
stock shaders. Native packs replace that terrain program; their effects do not stack
on top of the renderer's built-in terrain GLSL.

The current selected Zalith profile and live Minecraft GPU behavior remain unverified.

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

Output: `build/libs/PrismaNativeEngine-0.4.1-alpha.jar`, four ZIPs in `dist/`,
JUnit reports in `build/reports/tests/test/`, expanded GLSL/SPIR-V in
`build/native-smoke/`. GitHub Actions runs the Linux build/tests and uploads
artifacts. The prerelease also provides JAR, pack and evidence assets.
See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for provenance.
