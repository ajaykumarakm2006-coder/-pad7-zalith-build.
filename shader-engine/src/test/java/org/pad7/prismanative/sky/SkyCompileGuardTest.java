package org.pad7.prismanative.sky;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import java.nio.file.Files;
import java.nio.file.Path;
import static org.junit.jupiter.api.Assertions.*;

class SkyCompileGuardTest {
    @TempDir Path gameDir;
    @Test void survivesFailedCompileAndClearsAfterSuccess() throws Exception {
        SkyCompileGuard guard = new SkyCompileGuard(gameDir);
        assertFalse(guard.pending());
        guard.begin();
        assertTrue(guard.pending());
        assertTrue(Files.readString(guard.marker()).contains("auto stock fallback"));
        assertTrue(new SkyCompileGuard(gameDir).pending());
        guard.complete();
        assertFalse(guard.pending());
    }
}
