package org.pad7.prismanative.engine;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;

/** An interrupted activation selects stock rendering on the following launch. */
public final class RecoveryJournal {
    private final Path directory;
    private final Path marker;

    public RecoveryJournal(Path gameDir) {
        directory = gameDir.resolve("config/prismanative");
        marker = directory.resolve("activation.pending");
    }

    public boolean pending() { return Files.exists(marker, LinkOption.NOFOLLOW_LINKS); }

    public void begin(String name, String hash) throws IOException {
        if (Files.isSymbolicLink(directory) || Files.isSymbolicLink(directory.getParent())) {
            throw new IOException("PrismaNative recovery directory cannot be a symbolic link");
        }
        Files.createDirectories(directory);
        if (Files.isSymbolicLink(marker)) throw new IOException("Recovery marker cannot be a symbolic link");
        Path temporary = Files.createTempFile(directory, "activation-", ".tmp");
        try {
            Files.writeString(temporary, "pack=" + name.replace('\n', '_').replace('\r', '_')
                    + "\nsha256=" + hash + "\n", StandardCharsets.UTF_8);
            try {
                Files.move(temporary, marker, StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
            } catch (AtomicMoveNotSupportedException ignored) {
                Files.move(temporary, marker, StandardCopyOption.REPLACE_EXISTING);
            }
        } finally {
            Files.deleteIfExists(temporary);
        }
    }

    public void clear() throws IOException { Files.deleteIfExists(marker); }
}
