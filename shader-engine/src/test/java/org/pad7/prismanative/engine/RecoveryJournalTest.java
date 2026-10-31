package org.pad7.prismanative.engine;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;

import static org.junit.jupiter.api.Assertions.*;

class RecoveryJournalTest {
    @TempDir Path gameDir;

    @Test void interruptedActivationSurvivesSessionUntilExplicitlyCleared() throws Exception {
        RecoveryJournal journal = new RecoveryJournal(gameDir);
        assertFalse(journal.pending());
        journal.begin("sample.zip", "a".repeat(64));
        assertTrue(new RecoveryJournal(gameDir).pending());
        journal.clear();
        assertFalse(journal.pending());
        assertFalse(Files.exists(gameDir.resolve("worlds")));
        assertFalse(Files.exists(gameDir.resolve("options.txt")));
    }
}
