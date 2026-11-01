package org.pad7.prismanative.post;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import java.nio.file.Files;
import java.nio.file.Path;
import static org.junit.jupiter.api.Assertions.*;

class AdaptiveBloomPolicyTest {
    @TempDir Path dir;
    @Test void dropsToLiteOnlyAfterSustainedSlowFrames() {
        AdaptiveBloomPolicy policy = new AdaptiveBloomPolicy(16.67);
        for (int i=0;i<23;i++) assertEquals(AdaptiveBloomPolicy.Quality.BALANCED,policy.observe(24_000_000));
        assertEquals(AdaptiveBloomPolicy.Quality.LITE,policy.observe(24_000_000));
        for (int i=0;i<179;i++) assertEquals(AdaptiveBloomPolicy.Quality.LITE,policy.observe(14_000_000));
        assertEquals(AdaptiveBloomPolicy.Quality.BALANCED,policy.observe(14_000_000));
        assertEquals(204,policy.observedFrames());
    }
    @Test void rejectsInvalidBudgetOrWildFrameSamples() {
        assertThrows(IllegalArgumentException.class, () -> new AdaptiveBloomPolicy(0));
        AdaptiveBloomPolicy policy = new AdaptiveBloomPolicy(16.67);
        for(int i=0;i<100;i++) policy.observe(-1);
        assertEquals(0,policy.observedFrames());
    }
    @Test void readsSafeConfigAndRejectsInvalidOverrides() throws Exception {
        Path c = dir.resolve("config/prismanative");
        Files.createDirectories(c);
        Files.writeString(c.resolve("m6-performance.properties"), "bloom=lite\nframeBudgetMs=22\n");
        var v = M6PerformanceSettings.read(dir);
        assertEquals(M6PerformanceSettings.Mode.LITE, v.bloom());
        assertEquals(22.0, v.targetFrameMs());
        Files.writeString(c.resolve("m6-performance.properties"), "bloom=super\n");
        assertEquals(M6PerformanceSettings.defaults(), M6PerformanceSettings.read(dir));
    }
}
