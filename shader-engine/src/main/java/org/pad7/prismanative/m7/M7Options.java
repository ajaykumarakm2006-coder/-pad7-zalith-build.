package org.pad7.prismanative.m7;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.Properties;

/**
 * One M7 build, independently switchable GPU effects for fault isolation.
 * No settings in Minecraft's gameplay, input, HUD, or server are modified.
 */
public record M7Options(boolean bloom, boolean sunRays, boolean underwater,
                        boolean localLights, boolean clouds, float intensity) {
    public static final String PACK = "PrismaNative-Integrated-M7.zip";

    public static M7Options defaults() {
        return new M7Options(true, true, true, true, true, 0.68f);
    }

    public static M7Options load(Path gameDir) {
        Path f = gameDir.resolve("config/prismanative/m7-effects.properties");
        if (!Files.isRegularFile(f, LinkOption.NOFOLLOW_LINKS)
                || Files.isSymbolicLink(f)) return defaults();
        try {
            if (Files.size(f) > 4096) return defaults();
            Properties p = new Properties();
            try (InputStream in = Files.newInputStream(f)) { p.load(in); }
            float value = Float.parseFloat(p.getProperty("intensity", "0.68"));
            if (!Float.isFinite(value) || value < 0 || value > 1.0f) return defaults();
            return new M7Options(
                    Boolean.parseBoolean(p.getProperty("bloom", "true")),
                    Boolean.parseBoolean(p.getProperty("sunRays", "true")),
                    Boolean.parseBoolean(p.getProperty("underwater", "true")),
                    Boolean.parseBoolean(p.getProperty("localLights", "true")),
                    Boolean.parseBoolean(p.getProperty("clouds", "true")), value);
        } catch (IOException | IllegalArgumentException | SecurityException failure) {
            return defaults();
        }
    }
}
