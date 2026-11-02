#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/classes build/output
javac --release 21 -d build/classes \
  compile-only/net/fabricmc/loader/api/FabricLoader.java \
  compile-only/net/fabricmc/loader/api/entrypoint/PreLaunchEntrypoint.java \
  src/pad7/bridge/Pad7VulkanPreference.java
(cd build/classes && jar cf ../output/Pad7_NativeVulkan_26.3_Bridge_Experimental.jar pad7/bridge)
(cd resources && jar uf ../build/output/Pad7_NativeVulkan_26.3_Bridge_Experimental.jar fabric.mod.json)
jar tf build/output/Pad7_NativeVulkan_26.3_Bridge_Experimental.jar
