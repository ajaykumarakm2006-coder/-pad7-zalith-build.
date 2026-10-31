#!/usr/bin/env python3
"""Export small, deduplicated ABI fixtures from renderer JARs without Minecraft binaries."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--output", type=Path, required=True)
parser.add_argument("jars", type=Path, nargs="+")
args = parser.parse_args()
classes = ["render/shader/PipelineManager", "render/shader/ShaderLoadUtil", "render/shader/PipelineConfigs",
           "render/vertex/CustomVertexFormat", "render/chunk/WorldRenderer", "vulkan/Renderer",
           "vulkan/memory/MemoryManager", "vulkan/shader/Pipeline", "vulkan/shader/Pipeline$Builder",
           "vulkan/shader/PipelineConfig", "vulkan/shader/PipelineConfig$Builder",
           "vulkan/shader/GraphicsPipeline", "vulkan/shader/GraphicsPipeline$VertexInputDescription",
           "vulkan/shader/DescriptorSets", "vulkan/shader/PipelineState",
           "android/mixin/RendererMixin", "android/SurfaceRecovery"]
names = ["net/vulkanmod/" + name + ".class" for name in classes]
names += ["assets/vulkanmod/shaders/basic/terrain/terrain." + stage for stage in ("vsh", "fsh")]
names += ["assets/vulkanmod/shaders/include/" + name for name in ("light.glsl", "fog.glsl")]
objects, manifests = {}, []
for path in args.jars:
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    entries = {}
    with zipfile.ZipFile(path) as jar:
        for name in names:
            if name not in jar.namelist():
                continue
            data = jar.read(name)
            key = hashlib.sha256(data).hexdigest()
            objects[key] = data
            entries[name] = key
    manifests.append({"jarSha256": digest, "entries": entries})
args.output.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(args.output, "w", zipfile.ZIP_DEFLATED) as result:
    def write(name, data):
        info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        result.writestr(info, data)
    write("manifest.json", json.dumps({"schema": 1, "renderers": manifests}, indent=2, sort_keys=True))
    for key, data in sorted(objects.items()):
        write("objects/" + key, data)
print(f"Exported {len(manifests)} renderer snapshots, {len(objects)} unique entries, {args.output.stat().st_size} bytes")
