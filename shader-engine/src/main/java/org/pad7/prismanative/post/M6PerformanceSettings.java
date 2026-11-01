package org.pad7.prismanative.post;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.Locale;
import java.util.Properties;

/** Optional no-UI overrides for M6 bloom and frame-pacing budget. */
public record M6PerformanceSettings(Mode bloom, double targetFrameMs) {
    public enum Mode { ADAPTIVE, BALANCED, LITE, OFF }
    public static M6PerformanceSettings defaults() {
        return new M6PerformanceSettings(Mode.ADAPTIVE, 16.67);
    }
    public static M6PerformanceSettings read(Path gameDir) {
        Path file = gameDir.resolve("config/prismanative/m6-performance.properties");
        if (!Files.isRegularFile(file, LinkOption.NOFOLLOW_LINKS)
                || Files.isSymbolicLink(file)) return defaults();
        try {
            if (Files.size(file) > 4096) return defaults();
            Properties p = new Properties();
            try (InputStream in = Files.newInputStream(file)) { p.load(in); }
            Mode mode = Mode.valueOf(p.getProperty("bloom", "adaptive")
                    .trim().toUpperCase(Locale.ROOT));
            double ms = Double.parseDouble(p.getProperty("frameBudgetMs", "16.67"));
            if (!Double.isFinite(ms) || ms < 8.0 || ms > 100.0) return defaults();
            return new M6PerformanceSettings(mode, ms);
        } catch (IOException | IllegalArgumentException | SecurityException e) {
            return defaults();
        }
    }
}
