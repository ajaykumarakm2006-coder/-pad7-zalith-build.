# Renderer ABI fixtures

`renderer-snapshots.zip` contains selected VulkanMod class/shader entries, deduplicated
by SHA-256, and a manifest keyed by each complete source JAR's SHA-256. It contains
no Minecraft classes, worlds, settings or native libraries. These fixtures are test
resources and are not bundled in the Fabric mod JAR.

Source: Endiq-jar/VulkanMod-Android (`Vul`, a43c82539b07ce52f98b172c1d0eb3aea31bac4d)
and the user's existing Pad7 SurfaceRecovery variants. Retained upstream Apache-2.0
license: UPSTREAM-LICENSE.txt. The renderer project has mixed per-file notices; this
fixture scope is its pipeline/renderer classes and terrain/include assets.

Exported with `tools/export_renderer_snapshots.py` from the five JARs already saved
under the tablet's `Pad7Dev/source/PrismaNativeEngine-v04-CompatAudit/jars/`. The full
JAR hashes were recomputed during export. The manifest deliberately omits local
paths and includes only selected entries, not all contents of the original JARs.
The baseline snapshot is additionally compared with the downloaded public release
in CI. For other variants, fixtures reproduce the audited entries; they are not
an independent proof of the full original JAR hash. Runtime still hashes the full
installed JAR and requires its exact recognized digest.

Regenerate only from reviewed binaries. The test suite requires fixture coverage
for every accepted renderer, all Mixin injection sites, allocation-field types,
unchanged core draw/allocation classes, frame boundaries and native SPIR-V builder
operations. The early-Z path case correction is the sole normalized instruction
constant. These tests do not run Minecraft or Vulkan and do not certify GPU behavior.
