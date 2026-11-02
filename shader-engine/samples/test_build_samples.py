#!/usr/bin/env python3
"""Source-generation contracts only; these do not test Vulkan rendering."""
import hashlib
from pathlib import Path
import tempfile
import unittest
from zipfile import ZipFile
import build_samples


class SamplePackTests(unittest.TestCase):
    def test_two_builds_are_byte_identical(self):
        with tempfile.TemporaryDirectory() as first, tempfile.TemporaryDirectory() as second:
            a = build_samples.build(Path(first))
            b = build_samples.build(Path(second))
            self.assertEqual([p.name for p in a], [p.name for p in b])
            self.assertEqual(10, len(a))
            for left, right in zip(a, b):
                self.assertEqual(hashlib.sha256(left.read_bytes()).digest(),
                                 hashlib.sha256(right.read_bytes()).digest())

    def test_identity_preserves_exact_template_sources(self):
        identity = build_samples.build_definitions()["PrismaNative-Identity-v0.4.zip"]
        for stage in ("terrain.vsh", "terrain.fsh"):
            self.assertEqual((build_samples.TEMPLATES / stage).read_bytes(),
                             identity[build_samples.TERRAIN_ROOT + stage])

    def test_legacy_stages_preserve_published_shader_content(self):
        definitions = build_samples.build_definitions()
        releases = build_samples.ROOT.parent / "releases"
        for name in ("PrismaNative-Natural-v0.3.zip", "PrismaNative-WarmTorch-v0.3.zip"):
            with ZipFile(releases / name) as published:
                for stage in ("terrain.vsh", "terrain.fsh"):
                    path = build_samples.TERRAIN_ROOT + stage
                    # The published vertex file lacks the template's final newline.
                    # Ignore that formatting difference, preserve all GLSL content.
                    self.assertEqual(published.read(path).rstrip(b"\n"),
                                     definitions[name][path].rstrip(b"\n"))

    def test_daylight_pair_preserves_fixed_terrain_abi_and_draw_order(self):
        entries = build_samples.build_definitions()["PrismaNative-Daylight-v0.4.zip"]
        vertex = entries[build_samples.TERRAIN_ROOT + "terrain.vsh"].decode()
        fragment = entries[build_samples.TERRAIN_ROOT + "terrain.fsh"].decode()
        include = entries[build_samples.TERRAIN_ROOT + "prisma/daylight_lighting.glsl"].decode()
        for location, value_type, name in (
                (5, "vec3", "prismaRelativeWorldPosition"),
                (6, "vec2", "prismaBlockSkyLight")):
            self.assertIn(f"layout (location = {location}) out {value_type} {name};", vertex)
            self.assertIn(f"layout (location = {location}) in {value_type} {name};", fragment)
        self.assertIn("SectionOffsets[gl_InstanceIndex >> 2]", vertex)
        self.assertIn("layout (binding = 2) uniform SectionData", vertex)
        self.assertIn("layout (push_constant)", vertex)
        self.assertIn("layout(binding = 3) uniform sampler2D Sampler0", fragment)
        self.assertIn("layout (binding = 4) uniform sampler2D Sampler2", vertex)
        self.assertLess(fragment.index("color.rgb = prismaDaylight"),
                        fragment.index("color = mix(FogColor"))
        self.assertLess(fragment.index("color = mix(FogColor"),
                        fragment.index("if (color.a < AlphaCutout)"))
        self.assertIn("fragColor = apply_fog", fragment)
        self.assertIn("dFdx(relativeWorldPosition)", include)
        self.assertIn("1.0e-16", include)
        self.assertIn("sun direction is FIXED", entries["README.txt"].decode())

    def test_cloudscape_adds_a_complete_cloud_stage_pair(self):
        archive = build_samples.build_definitions()["PrismaNative-Cloudscape-v0.5.zip"]
        self.assertIn(build_samples.CLOUD_ROOT + "clouds.vsh", archive)
        self.assertIn(build_samples.CLOUD_ROOT + "clouds.fsh", archive)
        self.assertIn("cloud render families", archive["README.txt"].decode())

    def test_material_pack_keeps_real_light_channels_and_clouds(self):
        entries = build_samples.build_definitions()["PrismaNative-MaterialWater-M3.zip"]
        v = entries[build_samples.TERRAIN_ROOT + "terrain.vsh"].decode()
        f = entries[build_samples.TERRAIN_ROOT + "terrain.fsh"].decode()
        assert "prismaMaterialId = uint(Position.a) & 15u;" in v
        assert "prismaShadeMaterial" in f
        assert "prismaAnimationTime" in v and "prismaAnimationTime" in f
        assert build_samples.CLOUD_ROOT + "clouds.fsh" in entries
        assert "prisma/material_water.glsl" in str(entries.keys())
        assert "sample_lightmap2" in v

    def test_m4_contains_independent_real_sky_source_and_contact_shadow(self):
        e = build_samples.build_definitions()["PrismaNative-Atmosphere-Contact-M4.zip"]
        self.assertIn("shaders/basic/sky/atmosphere.glsl", e)
        self.assertIn("shaders/basic/terrain/prisma/contact_shadow.glsl", e)
        vs = e[build_samples.TERRAIN_ROOT + "terrain.vsh"].decode()
        fs = e[build_samples.TERRAIN_ROOT + "terrain.fsh"].decode()
        self.assertIn("prismaContactVisibility", vs)
        self.assertIn("prismaApplyContactShadow", fs)
        self.assertIn("prismaShadeMaterial", fs)
        self.assertIn("requires restart", e["README.txt"].decode().lower())

    def test_m5_bloom_opt_in_and_water_variant(self):
        packs = build_samples.build_definitions()
        m4 = packs["PrismaNative-Atmosphere-Contact-M4.zip"]
        m5 = packs["PrismaNative-MobileRenderGraph-M5.zip"]
        self.assertNotIn(build_samples.TERRAIN_ROOT + "prisma/bloom_marker.glsl", m4)
        self.assertIn(build_samples.TERRAIN_ROOT + "prisma/bloom_marker.glsl", m5)
        self.assertIn("vec3 sky = mix(", m5[build_samples.TERRAIN_ROOT
            + "prisma/material_water.glsl"].decode())
        self.assertIn(build_samples.SKY_ROOT + "atmosphere.glsl", m5)
        self.assertIn(build_samples.CLOUD_ROOT + "clouds.vsh", m5)

    def test_m6_renders_cpu_pregraded_clouds_and_reuses_face_normal(self):
        e = build_samples.build_definitions()["PrismaNative-EfficientAtmosphere-M6.zip"]
        m5 = build_samples.build_definitions()["PrismaNative-MobileRenderGraph-M5.zip"]
        v = e[build_samples.TERRAIN_ROOT + "terrain.vsh"].decode()
        f = e[build_samples.TERRAIN_ROOT + "terrain.fsh"].decode()
        water = e[build_samples.TERRAIN_ROOT + "prisma/material_water.glsl"].decode()
        cloud = e[build_samples.CLOUD_ROOT + "clouds.fsh"].decode()
        self.assertEqual(v, m5[build_samples.TERRAIN_ROOT + "terrain.vsh"].decode())
        self.assertIn("vec3 prismaFaceNormal = prismaGeometricNormal", f)
        self.assertIn("prismaDaylightNormal", f)
        self.assertIn("prismaAnimationTime, prismaFaceNormal", f)
        self.assertNotIn("prismaGeometricNormal(", water)
        self.assertIn("cos(wave0)", water)
        self.assertIn("cos(wave1)", water)
        self.assertNotIn("texture(", cloud)
        self.assertIn(build_samples.SKY_ROOT + "atmosphere.glsl", e)
        self.assertIn(build_samples.TERRAIN_ROOT + "prisma/bloom_marker.glsl", e)
        self.assertIn(build_samples.TERRAIN_ROOT + "prisma/contact_shadow.glsl", e)

    def test_m7_one_pack_contains_all_native_families(self):
        p = build_samples.build_definitions()["PrismaNative-Integrated-M7.zip"]
        self.assertIn(build_samples.TERRAIN_ROOT+"prisma/material_water.glsl",p)
        self.assertIn("id == 4u",p[build_samples.TERRAIN_ROOT+"prisma/material_water.glsl"].decode())
        self.assertIn(build_samples.SKY_ROOT+"atmosphere.glsl",p)
        self.assertIn("cloudCoord",p[build_samples.CLOUD_ROOT+"clouds.fsh"].decode())
        self.assertIn(build_samples.TERRAIN_ROOT+"prisma/bloom_marker.glsl",p)
        self.assertIn("M7",p["README.txt"].decode())

    def test_each_archive_is_native_and_has_notices(self):
        with tempfile.TemporaryDirectory() as directory:
            for path in build_samples.build(Path(directory)):
                with ZipFile(path) as archive:
                    self.assertIsNone(archive.testzip())
                    self.assertIn("format=1\ntarget=vulkanmod-terrain\n",
                                  archive.read("prisma-pack.properties").decode())
                    self.assertIn("ATTRIBUTION.txt", archive.namelist())
                    self.assertIn("UPSTREAM-LICENSE.txt", archive.namelist())
                    self.assertEqual(sorted(archive.namelist()), archive.namelist())
                    for entry in archive.infolist():
                        self.assertEqual(build_samples.FIXED_TIMESTAMP, entry.date_time)
                        self.assertFalse(entry.filename.startswith("/"))
                        self.assertNotIn("..", Path(entry.filename).parts)

    def test_template_drift_fails_instead_of_dropping_effect(self):
        with self.assertRaises(ValueError):
            build_samples.replace_once("missing", "anchor", "replacement")
        with self.assertRaises(ValueError):
            build_samples.replace_once("anchor anchor", "anchor", "replacement")


if __name__ == "__main__":
    unittest.main()
