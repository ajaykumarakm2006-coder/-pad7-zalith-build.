package org.pad7.prismanative.post;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;

/** A previous unsafe bloom run leaves this marker and disables the next boot. */
public final class BloomActivationGuard {
    private final Path dir;
    private final Path marker;

    public BloomActivationGuard(Path gameDir) {
        this(gameDir, "bloom-activation.pending");
    }

    public BloomActivationGuard(Path gameDir, String markerName) {
        if (!"bloom-activation.pending".equals(markerName)
                && !"m6-bloom-activation.pending".equals(markerName)
                && !"m7-activation.pending".equals(markerName))
            throw new IllegalArgumentException("Unrecognized bloom marker");
        dir = gameDir.resolve("config/prismanative");
        marker = dir.resolve(markerName);
    }

    public boolean pending() {
        return Files.exists(marker, LinkOption.NOFOLLOW_LINKS);
    }

    public void begin() throws IOException {
        if (Files.isSymbolicLink(dir) || Files.isSymbolicLink(dir.getParent()))
            throw new IOException("Unsafe post-processing recovery directory");
        Files.createDirectories(dir);
        if (Files.isSymbolicLink(marker)) throw new IOException("Unsafe bloom activation marker");
        Files.writeString(marker, "PrismaNative M5 bloom probation; stock bloom on next boot if interrupted\n");
    }

    public void complete() throws IOException {
        if (Files.isSymbolicLink(marker)) throw new IOException("Unsafe bloom marker");
        Files.deleteIfExists(marker);
    }

    public Path marker() { return marker; }
}
