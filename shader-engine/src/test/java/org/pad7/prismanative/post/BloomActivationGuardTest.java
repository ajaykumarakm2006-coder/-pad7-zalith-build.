package org.pad7.prismanative.post;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import java.nio.file.Files;
import java.nio.file.Path;
import static org.junit.jupiter.api.Assertions.*;

class BloomActivationGuardTest {
    @TempDir Path root;

    @Test void detectsInterruptedBloomActivationAcrossRuns() throws Exception {
        var a = new BloomActivationGuard(root);
        assertFalse(a.pending());
        a.begin();
        assertTrue(Files.readString(a.marker()).contains("stock bloom on next boot"));
        assertTrue(new BloomActivationGuard(root).pending());
        a.complete();
        assertFalse(new BloomActivationGuard(root).pending());
    }
}
