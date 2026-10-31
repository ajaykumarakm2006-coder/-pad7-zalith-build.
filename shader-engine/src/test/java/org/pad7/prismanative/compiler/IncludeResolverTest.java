package org.pad7.prismanative.compiler;

import org.junit.jupiter.api.Test;

import java.util.Map;

import static org.junit.jupiter.api.Assertions.*;

class IncludeResolverTest {
    private static final String ROOT = "shaders/basic/terrain/terrain.vsh";

    @Test
    void expandsRelativeRootAndAllowlistedBackendIncludesWithLineMarkers() {
        String expanded = IncludeResolver.expand(ROOT,
                "#version 450\n#include \"local.glsl\"\n#include \"/lib/common.glsl\"\n#include \"light.glsl\"\nvoid main() {}",
                Map.of("shaders/basic/terrain/local.glsl", "const float local = 1.;",
                        "shaders/lib/common.glsl", "const float common = 2.;"),
                name -> name.equals("light.glsl") ? "const float backend = 3.;" : null);
        assertTrue(expanded.contains("const float local"));
        assertTrue(expanded.contains("const float common"));
        assertTrue(expanded.contains("const float backend"));
        assertTrue(expanded.contains("#line 3 1"));
        assertTrue(expanded.startsWith("#version 450"));
    }

    @Test
    void ignoresIncludesInsideCommentsAndAcceptsPreambleComments() {
        String source = "/* preamble */\n#version 460\n/*\n#include \"missing.glsl\"\n*/\n// #include \"no.glsl\"\nvoid main(){}";
        assertTrue(IncludeResolver.expand(ROOT, source, Map.of(), ignored -> null).contains("void main()"));
    }

    @Test
    void refusesTraversalCyclesMacrosAndMissingFiles() {
        for (String include : new String[]{"../../../../escape.glsl", "../..//../shaders/again.glsl", "C:\\outside", "/../outside"}) {
            assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                    "#version 450\n#include \"" + include + "\"", Map.of(), ignored -> null));
        }
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#version 450\n#include \"cycle.glsl\"", Map.of("shaders/basic/terrain/cycle.glsl", "#include \"cycle.glsl\""), ignored -> null));
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#version 450\n#include MACRO", Map.of(), ignored -> null));
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#version 450\n#include \"arbitrary-classpath.glsl\"", Map.of(), ignored -> "not allowlisted"));
    }

    @Test
    void refusesVersionInIncludeAndBudgetsLargeExpandedSources() {
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#version 450\n#include \"bad.glsl\"", Map.of("shaders/basic/terrain/bad.glsl", "#version 450"), ignored -> null));
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#version 450\n" + " ".repeat(2 * 1024 * 1024), Map.of(), ignored -> null));
        assertThrows(ShaderCompilationException.class, () -> IncludeResolver.expand(ROOT,
                "#define WRONG_ORDER 1\n#version 450", Map.of(), ignored -> null));
    }
}
