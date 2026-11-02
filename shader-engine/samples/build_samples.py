#!/usr/bin/env python3
"""Build deterministic native terrain packs without touching a game profile.

Legacy v0.3 stages/names are retained. Identity uses the unchanged templates.
Daylight is original scene shading: no compatibility or GPU-validation claim.
"""
from __future__ import annotations
import argparse
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
TEMPLATES = ROOT / "samples/templates"
DEFAULT_OUT = ROOT / "dist"
FIXED_TIMESTAMP = (2020, 1, 1, 0, 0, 0)
TERRAIN_ROOT = "shaders/basic/terrain/"
CLOUD_ROOT = "shaders/basic/clouds/"
SKY_ROOT = "shaders/basic/sky/"


def replace_once(source: str, anchor: str, replacement: str) -> str:
    if source.count(anchor) != 1:
        raise ValueError(f"Expected exactly one template anchor: {anchor!r}")
    return source.replace(anchor, replacement, 1)


def legacy_sources(vertex: str, fragment: str, tint: tuple[float, float, float],
                   strength: float) -> tuple[str, str]:
    vertex_out = "layout (location = 4) out flat float fadeFactor;"
    vertex_assign = "    vertexColor = Color * sample_lightmap2(Sampler2, Position.a);"
    fragment_in = "layout (location = 4) in flat float fadeFactor;"
    fragment_before_fog = "    fragColor = apply_fog("
    vertex = replace_once(vertex, vertex_out,
                          vertex_out + "\nlayout (location = 5) out float prismaLocalLight;")
    vertex = replace_once(vertex, vertex_assign, vertex_assign + """
    uint packedLight = uint(Position.a);
    float blockLight = float((packedLight >> 12) & 15u) / 15.0;
    float skyLight = float((packedLight >> 4) & 15u) / 15.0;
    prismaLocalLight = clamp(blockLight - skyLight * 0.65, 0.0, 1.0);""")
    fragment = replace_once(fragment, fragment_in,
                            fragment_in + "\nlayout (location = 5) in float prismaLocalLight;")
    grade = (f"    color.rgb *= mix(vec3(1.0), "
             f"vec3({tint[0]:.3f}, {tint[1]:.3f}, {tint[2]:.3f}), "
             f"clamp(prismaLocalLight, 0.0, 1.0) * {strength:.2f});\n")
    return vertex, replace_once(fragment, fragment_before_fog, grade + fragment_before_fog)


def daylight_sources(vertex: str, fragment: str) -> tuple[str, str]:
    vertex_out = "layout (location = 4) out flat float fadeFactor;"
    fragment_in = "layout (location = 4) in flat float fadeFactor;"
    vertex = replace_once(vertex, vertex_out, vertex_out + """
layout (location = 5) out vec3 prismaRelativeWorldPosition;
layout (location = 6) out vec2 prismaBlockSkyLight;""")
    fragment = replace_once(fragment, fragment_in, fragment_in + """
layout (location = 5) in vec3 prismaRelativeWorldPosition;
layout (location = 6) in vec2 prismaBlockSkyLight;""")
    position_assign = "    const vec3 pos = getVertexPosition();"
    vertex = replace_once(vertex, position_assign, position_assign + """
    // Camera-relative section/model offsets retain the original world axes.
    prismaRelativeWorldPosition = pos;
    uint prismaPackedLight = uint(Position.a);
    prismaBlockSkyLight = vec2(float((prismaPackedLight >> 12) & 15u),
                              float((prismaPackedLight >> 4) & 15u)) / 15.0;""")
    fog_include = '#include "fog.glsl"'
    fragment = replace_once(fragment, fog_include,
                            fog_include + '\n#include "prisma/daylight_lighting.glsl"')
    fade = "    color = mix(FogColor * vec4(1, 1, 1, color.a), color, fadeFactor);"
    fragment = replace_once(fragment, fade, """    // Scene lighting precedes fade, cutout and the renderer's original fog.
    color.rgb = prismaDaylight(color.rgb, prismaRelativeWorldPosition,
                               prismaBlockSkyLight, FogColor.rgb);
""" + fade)
    return vertex, fragment


def material_sources(vertex: str, fragment: str) -> tuple[str, str]:
    """Native material IDs come from unused low bits in compressed light.
    The original lightmap sample masks bits 4..7 and 12..15 unchanged.
    Shader stages retain exactly the terrain Vulkan binding contract.
    """
    vertex, fragment = daylight_sources(vertex, fragment)
    vertex = replace_once(vertex,
        "layout (location = 6) out vec2 prismaBlockSkyLight;",
        """layout (location = 6) out vec2 prismaBlockSkyLight;
layout (location = 7) out flat uint prismaMaterialId;
layout (location = 8) out flat float prismaAnimationTime;""")
    vertex = replace_once(vertex,
        "    uint prismaPackedLight = uint(Position.a);",
        """    prismaMaterialId = uint(Position.a) & 15u;
    // CurrentTime is the renderer's wall clock in milliseconds, not world day.
    prismaAnimationTime = float(CurrentTime % 600000) * 0.001;
    uint prismaPackedLight = uint(Position.a);""")
    fragment = replace_once(fragment,
        "layout (location = 6) in vec2 prismaBlockSkyLight;",
        """layout (location = 6) in vec2 prismaBlockSkyLight;
layout (location = 7) in flat uint prismaMaterialId;
layout (location = 8) in flat float prismaAnimationTime;""")
    fragment = replace_once(fragment,
        '#include "prisma/daylight_lighting.glsl"',
        '#include "prisma/daylight_lighting.glsl"\n#include "prisma/material_water.glsl"')
    fragment = replace_once(fragment,
        "                               prismaBlockSkyLight, FogColor.rgb);",
        """                               prismaBlockSkyLight, FogColor.rgb);
    // Real material IDs: 1 water, 2 lava, 3 emissive; glass remains 0.
    color = prismaShadeMaterial(color, prismaRelativeWorldPosition,
                                FogColor.rgb, prismaMaterialId,
                                prismaAnimationTime);""")
    return vertex, fragment


def contact_shadow_sources(vertex: str, fragment: str) -> tuple[str, str]:
    # Extend existing material shader with a separate interpolated 4-bit
    # CPU contact-occlusion channel stored in compressed vertex light.
    vertex, fragment = material_sources(vertex, fragment)
    vertex = replace_once(vertex,
        "layout (location = 8) out flat float prismaAnimationTime;",
        """layout (location = 8) out flat float prismaAnimationTime;
layout (location = 9) out flat float prismaContactVisibility;""")
    fragment = replace_once(fragment,
        "layout (location = 8) in flat float prismaAnimationTime;",
        """layout (location = 8) in flat float prismaAnimationTime;
layout (location = 9) in flat float prismaContactVisibility;""")
    vertex = replace_once(vertex,
        "    prismaMaterialId = uint(Position.a) & 15u;",
        """    prismaMaterialId = uint(Position.a) & 15u;
    prismaContactVisibility = float((uint(Position.a) >> 8) & 15u) / 15.0;""")
    fragment = replace_once(fragment,
        '#include "prisma/material_water.glsl"',
        '#include "prisma/material_water.glsl"\n#include "prisma/contact_shadow.glsl"')
    fragment = replace_once(fragment,
        """                                prismaAnimationTime);""",
        """                                prismaAnimationTime);
    color.rgb = prismaApplyContactShadow(color.rgb, prismaBlockSkyLight.y,
                                        prismaContactVisibility);""")
    return vertex, fragment


def pack_entries(name: str, description: str, vertex: str,
                 fragment: str) -> dict[str, bytes]:
    manifest = ("format=1\ntarget=vulkanmod-terrain\n"
                f"name={name}\ndescription={description}\n")
    return {
        "prisma-pack.properties": manifest.encode("utf-8"),
        TERRAIN_ROOT + "terrain.vsh": vertex.encode("utf-8"),
        TERRAIN_ROOT + "terrain.fsh": fragment.encode("utf-8"),
        "ATTRIBUTION.txt": (TEMPLATES / "ATTRIBUTION.txt").read_bytes(),
        "UPSTREAM-LICENSE.txt": (TEMPLATES / "UPSTREAM-LICENSE.txt").read_bytes(),
    }


def build_definitions() -> dict[str, dict[str, bytes]]:
    vertex = (TEMPLATES / "terrain.vsh").read_text(encoding="utf-8")
    fragment = (TEMPLATES / "terrain.fsh").read_text(encoding="utf-8")
    definitions = {}
    for filename, name, tint, strength in [
        ("PrismaNative-Natural-v0.3.zip", "Natural", (1.04, 0.995, 0.96), 0.40),
        ("PrismaNative-WarmTorch-v0.3.zip", "Warm Torch", (1.11, 0.985, 0.89), 0.72),
    ]:
        vsh, fsh = legacy_sources(vertex, fragment, tint, strength)
        definitions[filename] = pack_entries(
            name, "Legacy v0.3 packed-lightmap tint fixture", vsh, fsh)
    definitions["PrismaNative-Identity-v0.4.zip"] = pack_entries(
        "Native Identity", "Unchanged VulkanMod terrain stages for ABI regression",
        vertex, fragment)
    vsh, fsh = daylight_sources(vertex, fragment)
    daylight = pack_entries(
        "Native Daylight", "Experimental fixed-direction faceted terrain lighting",
        vsh, fsh)
    daylight[TERRAIN_ROOT + "prisma/daylight_lighting.glsl"] = (
        TEMPLATES / "daylight_lighting.glsl").read_bytes()
    daylight["README.txt"] = (
        "PrismaNative Native Daylight experiment\n"
        "Uses existing terrain draws, no fullscreen effects and no new descriptors.\n"
        "The artistic sun direction is FIXED, not synchronized with world time.\n"
        "CurrentTime is deliberately not treated as Minecraft day time.\n"
        "Face normals are derivatives of terrain position, not authored normals.\n"
        "Uses existing block/sky light; no new gameplay or dynamic light sources.\n"
        "No cast shadows, water/reflections, PBR, PC GLSL or Bedrock compatibility.\n"
        "Preserves terrain alpha, cutout, chunk fade, texture sampling and fog.\n"
        "Native compilation is not Android GPU rendering validation.\n"
    ).encode("utf-8")
    definitions["PrismaNative-Daylight-v0.4.zip"] = daylight
    # New independent Vulkan cloud pipeline. This pack is for testing the
    # terrain+clouds engine path; it is not a replacement for a sky render pass.
    cloud = pack_entries(
        "Cloudscape Native",
        "Original Android native terrain + separate cloud Vulkan shader pipeline",
        vsh, fsh)
    cloud[TERRAIN_ROOT + "prisma/daylight_lighting.glsl"] = (
        TEMPLATES / "daylight_lighting.glsl").read_bytes()
    for stage in ("clouds.vsh", "clouds.fsh"):
        cloud[CLOUD_ROOT + stage] = (TEMPLATES / stage).read_bytes()
    cloud["README.txt"] = (
        "PrismaNative Cloudscape v0.5 / terrain + cloud render families.\n"
        "Requires PrismaNative multi-pipeline engine build, not v0.4.\n"
        "No render graph, directional shadow casting, sky background replacement,\n"
        "or water-specific material rendering is implemented here.\n"
        "Original native GLSL, no desktop shader translation.\n"
    ).encode("utf-8")
    definitions["PrismaNative-Cloudscape-v0.5.zip"] = cloud
    materialVertex, materialFragment = material_sources(vertex, fragment)
    material = pack_entries(
        "PrismaNative MaterialWater",
        "Native tagged-water ripples, lava glow, emissive blocks, terrain and clouds",
        materialVertex, materialFragment)
    material[TERRAIN_ROOT + "prisma/daylight_lighting.glsl"] = (
        TEMPLATES / "daylight_lighting.glsl").read_bytes()
    material[TERRAIN_ROOT + "prisma/material_water.glsl"] = (
        TEMPLATES / "material_water.glsl").read_bytes()
    for stage in ("clouds.vsh", "clouds.fsh"):
        material[CLOUD_ROOT + stage] = (TEMPLATES / stage).read_bytes()
    material["README.txt"] = (
        "PrismaNative MaterialWater M3 native graphics experiment.\n"
        "Requires PrismaNative M3 engine with its fluid/block vertex-material tagging hooks.\n"
        "Water, lava and emissive material IDs are encoded in previously unused\n"
        "low 4 bits of compressed terrain light; original block/sky light preserved.\n"
        "No cast shadows, dedicated sky background renderer, refraction, real fluid\n"
        "simulation, or offscreen reflection texture yet. Visual ripple only.\n"
        "Android GPU rendering must be tested separately.\n"
    ).encode("utf-8")
    definitions["PrismaNative-MaterialWater-M3.zip"] = material
    m4v, m4f = contact_shadow_sources(vertex, fragment)
    m4 = pack_entries(
        "PrismaNative M4 Atmosphere + Contact",
        "Tagged water and block effects, real sky-disc gradient, short-range fixed-direction block contact shadows",
        m4v, m4f)
    for stage in ("daylight_lighting.glsl", "material_water.glsl", "contact_shadow.glsl"):
        m4[TERRAIN_ROOT + "prisma/" + stage] = (TEMPLATES / stage).read_bytes()
    for stage in ("clouds.vsh", "clouds.fsh"):
        m4[CLOUD_ROOT + stage] = (TEMPLATES / stage).read_bytes()
    m4[SKY_ROOT + "atmosphere.glsl"] = (TEMPLATES / "atmosphere.glsl").read_bytes()
    m4["README.txt"] = (
        "PrismaNative M4 mobile Vulkan world-effects prototype.\n"
        "Opt-in atmospheric sky replaces the stock sky-disc shader source\n"
        "through the existing VulkanMod sky renderer. Requires restart after\n"
        "changing this shader pack because Minecraft caches its sky pipeline.\n"
        "Shadow is short-range fixed-direction CPU voxel contact occlusion\n"
        "encoded in spare lightmap bits, not a GPU sun shadow-depth map.\n"
        "Water gets analytical ripples/sky tinted Fresnel, not true scene reflection.\n"
        "No moving sun shadows, offscreen depth atlas, fluid gameplay changes.\n"
        "Unknown shaders fail closed and preserve the original rendering.\n"
    ).encode("utf-8")
    definitions["PrismaNative-Atmosphere-Contact-M4.zip"] = m4
    # M5 keeps every M4 shader and changes only tagged water shading,
    # plus explicit opt-in for an engine-owned post-processing render graph.
    m5 = dict(m4)
    m5["prisma-pack.properties"] = (
        "format=1\ntarget=vulkanmod-terrain\n"
        "name=PrismaNative M5 Mobile RenderGraph\n"
        "description=Native water+sky+contact light plus opt-in post bloom\n"
    ).encode("utf-8")
    m5[TERRAIN_ROOT + "prisma/material_water.glsl"] = (
        TEMPLATES / "material_water_m5.glsl").read_bytes()
    m5[TERRAIN_ROOT + "prisma/bloom_marker.glsl"] = (
        TEMPLATES / "bloom_marker.glsl").read_bytes()
    m5["README.txt"] = (
        "PrismaNative M5 multicore + Vulkan post bloom and material water.\n"
        "Shaderc and pack validation run in bounded CPU workers; Vulkan GPU\n"
        "resource creation and GPU draws remain on the renderer thread.\n"
        "Bloom uses five existing Minecraft/VulkanMod post passes; full-res\n"
        "base scene is not blurred. Low-res blur targets are 800x534.\n"
        "The glow is bright-pixel bloom, not local dynamic lighting.\n"
        "The fixed-direction M4 block-occlusion path remains unchanged.\n"
        "Real moving GPU shadow maps and scene water reflections NOT implemented.\n"
        "All changes visual-only. Test GPU/CPU cost on actual Pad7.\n"
    ).encode("utf-8")
    definitions["PrismaNative-MobileRenderGraph-M5.zip"] = m5

    # M6: identical terrain descriptors, but one normal feeds both daylight
    # and tagged-water shading. CPU prepares cloud colors/mesh boundaries.
    m6 = dict(m5)
    m6["prisma-pack.properties"] = (
        "format=1\ntarget=vulkanmod-terrain\n"
        "name=PrismaNative M6 Efficient Atmosphere\n"
        "description=CPU cloud atlas + mobile water + adaptive low-resolution bloom\n"
    ).encode("utf-8")
    m6_fragment = m6[TERRAIN_ROOT + "terrain.fsh"].decode("utf-8")
    m6_fragment = replace_once(m6_fragment,
        "    color.rgb = prismaDaylight(color.rgb, prismaRelativeWorldPosition,\n"
        "                               prismaBlockSkyLight, FogColor.rgb);",
        "    vec3 prismaFaceNormal = prismaGeometricNormal(prismaRelativeWorldPosition);\n"
        "    color.rgb = prismaDaylightNormal(color.rgb, prismaRelativeWorldPosition,\n"
        "                                     prismaBlockSkyLight, FogColor.rgb, prismaFaceNormal);")
    m6_fragment = replace_once(m6_fragment,
        "                                prismaAnimationTime);",
        "                                prismaAnimationTime, prismaFaceNormal);")
    m6[TERRAIN_ROOT + "terrain.fsh"] = m6_fragment.encode("utf-8")
    m6[TERRAIN_ROOT + "prisma/daylight_lighting.glsl"] = (
        TEMPLATES / "daylight_lighting_m6.glsl").read_bytes()
    m6[TERRAIN_ROOT + "prisma/material_water.glsl"] = (
        TEMPLATES / "material_water_m6.glsl").read_bytes()
    m6[CLOUD_ROOT + "clouds.vsh"] = (TEMPLATES / "clouds_m6.vsh").read_bytes()
    m6[CLOUD_ROOT + "clouds.fsh"] = (TEMPLATES / "clouds_m6.fsh").read_bytes()
    m6["README.txt"] = (
        "PrismaNative M6: real CPU cloud-cell preprocessing + fewer cloud side walls.\n"
        "CPU cloud effect requires this exact M6 filename selected in PrismaNative\n"
        "settings at Minecraft launch; reload resources/restart after switching.\n"
        "M6 cloud shader uses existing VulkanMod geometry and uniform ABI;\n"
        "the shape is stylized, NOT true volumetric clouds or raymarching.\n"
        "Water shares the terrain face normal, uses two waves and cheap sky tint.\n"
        "No true water-scene reflection, depth refraction or gameplay changes.\n"
        "M6 bloom has 4 post-passes and uses smaller low-resolution targets;\n"
        "quality is adaptive from CPU frame pacing, not GPU timing.\n"
        "Existing M4 short-range shadows remain; NO full moving-sun shadows.\n"
        "Device screenshots and GPU frame timing remain mandatory for claims.\n"
    ).encode("utf-8")
    definitions["PrismaNative-EfficientAtmosphere-M6.zip"] = m6

    # M7: one integrated native shaderpack; configurable effects live inside
    # the matching engine JAR, not separate packs the player must test.
    m7 = dict(m6)
    m7["prisma-pack.properties"] = (
        "format=1\\ntarget=vulkanmod-terrain\\n"
        "name=PrismaNative M7 Integrated Mobile\\n"
        "description=Daylight correction, under-ice water, new clouds, dynamic scene post\\n"
    ).replace("\\n", "\n").encode("utf-8")
    for include, template in (
        ("daylight_lighting.glsl", "daylight_lighting_m7.glsl"),
        ("material_water.glsl", "material_water_m7.glsl"),
        ("contact_shadow.glsl", "contact_shadow_m7.glsl"),
    ):
        m7[TERRAIN_ROOT + "prisma/" + include] = (TEMPLATES / template).read_bytes()
    for stage in ("clouds.vsh", "clouds.fsh"):
        m7[CLOUD_ROOT + stage] = (
            TEMPLATES / ("clouds_m7." + stage.split(".")[-1])).read_bytes()
    m7[SKY_ROOT + "atmosphere.glsl"] = (
        TEMPLATES / "atmosphere_m7.glsl").read_bytes()
    m7["README.txt"] = (
        "M7: one integrated Android test profile with independent effect flags.\\n"
        "New M7 world-space post uses main color and depth with updated CPU scene UBO.\\n"
        "Rays are depth-occluded radial shafts, camera submersion applies underwater\\n"
        "absorption/caustics, and four cached nearby sources give screen-space light.\\n"
        "True raytraced lights or GPU light-depth shadow maps are NOT present.\\n"
        "Water covered by ice/glass is explicitly unreflective; normal surface\\n"
        "has cheap sky Fresnel, not reflected buildings. Day/night base uses\\n"
        "the original Minecraft lightmap, not an artificial constant sun.\\n"
        "Clouds use CPU alpha shaping and wavy cloud tops, not volumetric clouds.\\n"
        "Restart after selecting the pack for cloud/sky/material changes.\\n"
        "Check M7 logs for depth/UBO compatibility before trusting GPU visuals.\\n"
    ).replace("\\n", "\n").encode("utf-8")
    definitions["PrismaNative-Integrated-M7.zip"] = m7
    return definitions


def write_pack(path: Path, entries: dict[str, bytes]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(path, "w", compression=ZIP_DEFLATED, compresslevel=7) as archive:
        for name, content in sorted(entries.items()):
            entry = ZipInfo(name, date_time=FIXED_TIMESTAMP)
            entry.compress_type = ZIP_DEFLATED
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, content, compress_type=ZIP_DEFLATED, compresslevel=7)


def build(output: Path) -> list[Path]:
    artifacts = []
    for filename, entries in build_definitions().items():
        path = output / filename
        write_pack(path, entries)
        artifacts.append(path)
    return artifacts


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()
    for artifact in build(args.output_dir):
        print(f"Built {artifact}")


if __name__ == "__main__":
    main()
