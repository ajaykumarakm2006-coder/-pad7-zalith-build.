package org.pad7.prismanative;

import java.nio.file.Path;

public class NativePackSourceTest {
    public static void main(String[] args) throws Exception {
        Path gameDir = Path.of(args[0]);
        String expected = args[1];
        String path = "jar:file:/example/vulkan.jar!/assets/vulkanmod/shaders/basic/";
        String vertex = NativePackSource.getOverride(gameDir, path, "terrain/terrain.vsh");
        String fragment = NativePackSource.getOverride(gameDir, path, "terrain/terrain.fsh");
        if (expected.equals("enabled")) {
            if (vertex == null || fragment == null || !fragment.contains("prismaLocalLight"))
                throw new AssertionError("Expected two native shader stage overrides");
        } else {
            if (vertex != null || fragment != null) throw new AssertionError("Expected fail-closed fallback");
        }
        if (NativePackSource.getOverride(gameDir, path, "blit/blit.fsh") != null)
            throw new AssertionError("Non-terrain shader was overridden");
        if (NativePackSource.getOverride(gameDir, "other://renderer/shaders/basic/", "terrain/terrain.vsh") != null)
            throw new AssertionError("Non-VulkanMod path was overridden");
        if (!NativePackSource.injectDefines("#version 450\nvoid main() {}", java.util.List.of("TEST_SWITCH")).contains("#define TEST_SWITCH"))
            throw new AssertionError("Macro injection failed");
        System.out.println("PASS NativePackSourceTest: " + expected);
    }
}
