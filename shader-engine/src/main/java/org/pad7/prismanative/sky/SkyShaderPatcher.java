package org.pad7.prismanative.sky;

import java.util.Objects;

/**
 * Strict, opt-in sky-stage patch. Keeps Mojang/VulkanMod's existing sky
 * shader uniforms, fog path, vertex format and Vulkan render pass.
 * Adds one interpolated direction and a color-grade call; unknown sky
 * shader revisions fail closed and retain their original source.
 */
public final class SkyShaderPatcher {
    public static final String PACK_INCLUDE = "shaders/basic/sky/atmosphere.glsl";
    private static final String VERTEX_MARK = "out float sphericalVertexDistance;";
    private static final String FRAGMENT_MARK = "in float sphericalVertexDistance;";
    private static final String MAIN = "void main() {";
    private static final String HOOK =
            "    fragColor.rgb = prismaAtmosphere(fragColor.rgb, FogColor.rgb, "
                    + "ColorModulator.rgb, normalize(prismaSkyDirection));\n";

    private SkyShaderPatcher() {}

    public static String vertex(String original) {
        Objects.requireNonNull(original);
        expectExactlyOnce(original, VERTEX_MARK);
        expectExactlyOnce(original, MAIN);
        if (!original.contains("in vec3 Position;")
                || !original.contains("sphericalVertexDistance = fog_spherical_distance(Position);")) {
            throw new IllegalArgumentException("Unknown sky vertex interface; retaining stock");
        }
        return original.replace(VERTEX_MARK,
                VERTEX_MARK + "\nout vec3 prismaSkyDirection;")
                .replace(MAIN, MAIN + "\n    prismaSkyDirection = Position;");
    }

    public static String fragment(String original, String atmosphereFunctions) {
        Objects.requireNonNull(original);
        Objects.requireNonNull(atmosphereFunctions);
        expectExactlyOnce(original, FRAGMENT_MARK);
        expectExactlyOnce(original, MAIN);
        if (!original.contains("fragColor = apply_fog(")
                || !original.contains("out vec4 fragColor;")
                || !atmosphereFunctions.contains("vec3 prismaAtmosphere(")
                || atmosphereFunctions.length() > 64 * 1024) {
            throw new IllegalArgumentException("Sky fragment source or native effect is incompatible");
        }
        int end = original.lastIndexOf('}');
        if (end < original.indexOf(MAIN) || !original.substring(end + 1).isBlank()) {
            throw new IllegalArgumentException("Sky fragment main has an unrecognized ending");
        }
        String result = original.replace(FRAGMENT_MARK,
                FRAGMENT_MARK + "\nin vec3 prismaSkyDirection;")
                .replace(MAIN, atmosphereFunctions + "\n\n" + MAIN);
        end = result.lastIndexOf('}');
        return result.substring(0, end) + HOOK + result.substring(end);
    }

    private static void expectExactlyOnce(String src, String anchor) {
        int start = src.indexOf(anchor);
        if (start < 0 || src.indexOf(anchor, start + anchor.length()) >= 0) {
            throw new IllegalArgumentException("Sky shader source mismatch: " + anchor);
        }
    }
}
