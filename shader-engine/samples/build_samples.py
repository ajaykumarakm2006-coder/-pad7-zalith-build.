#!/usr/bin/env python3
"""Build two native VulkanMod terrain shader packs without touching the game."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
VM = ROOT / "samples/templates"
OUT = ROOT / "dist"
OUT.mkdir(parents=True, exist_ok=True)

vertex = (VM / "terrain.vsh").read_text()
fragment = (VM / "terrain.fsh").read_text()
vertex_out = "layout (location = 4) out flat float fadeFactor;"
vertex_assign = "    vertexColor = Color * sample_lightmap2(Sampler2, Position.a);"
fragment_in = "layout (location = 4) in flat float fadeFactor;"
fragment_before_fog = "    fragColor = apply_fog("
assert vertex.count(vertex_out) == vertex.count(vertex_assign) == 1
assert fragment.count(fragment_in) == fragment.count(fragment_before_fog) == 1

# Existing vanilla block-/sky-light signals. No new light sources or texture fetches.
vertex = vertex.replace(vertex_out, vertex_out + "\nlayout (location = 5) out float prismaLocalLight;")
vertex = vertex.replace(vertex_assign, vertex_assign + """
    uint packedLight = uint(Position.a);
    float blockLight = float((packedLight >> 12) & 15u) / 15.0;
    float skyLight = float((packedLight >> 4) & 15u) / 15.0;
    prismaLocalLight = clamp(blockLight - skyLight * 0.65, 0.0, 1.0);""")
fragment = fragment.replace(fragment_in, fragment_in + "\nlayout (location = 5) in float prismaLocalLight;")

packs = [
    ("PrismaNative-Natural-v0.3.zip", "Natural", (1.04, 0.995, 0.96), 0.40),
    ("PrismaNative-WarmTorch-v0.3.zip", "Warm Torch", (1.11, 0.985, 0.89), 0.72),
]
for filename, name, tint, strength in packs:
    grade = (f"    color.rgb *= mix(vec3(1.0), "
             f"vec3({tint[0]:.3f}, {tint[1]:.3f}, {tint[2]:.3f}), "
             f"clamp(prismaLocalLight, 0.0, 1.0) * {strength:.2f});\n")
    fsh = fragment.replace(fragment_before_fog, grade + fragment_before_fog)
    assert "layout (location = 5) in float prismaLocalLight;" in fsh
    assert "layout (location = 5) out float prismaLocalLight;" in vertex
    with ZipFile(OUT / filename, "w", compression=ZIP_DEFLATED, compresslevel=7) as z:
        z.writestr("prisma-pack.properties", f"format=1\ntarget=vulkanmod-terrain\nname={name}\n")
        z.writestr("shaders/basic/terrain/terrain.vsh", vertex)
        z.writestr("shaders/basic/terrain/terrain.fsh", fsh)
    print(f"Built {OUT / filename}")
