package org.pad7.prismanative.sky;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;

/**
 * One-time guard against a patched sky shader that prevents Minecraft from
 * starting. A .pending marker survives a crash and disables sky patching on
 * the next launch. After VkGpuDevice successfully precompiles the sky
 * pipeline, the marker is cleared.
 */
public final class SkyCompileGuard {
    private final Path root;
    private final Path marker;

    public SkyCompileGuard(Path gameDir) {
        this.root = gameDir.resolve("config/prismanative");
        this.marker = root.resolve("sky-compile.pending");
    }

    public boolean pending() {
        return Files.exists(marker, LinkOption.NOFOLLOW_LINKS);
    }

    public void begin() throws IOException {
        if (Files.isSymbolicLink(root) || Files.isSymbolicLink(root.getParent()))
            throw new IOException("Unsafe sky recovery directory");
        Files.createDirectories(root);
        if (Files.isSymbolicLink(marker)) throw new IOException("Unsafe sky recovery marker");
        Files.writeString(marker, "Sky shader compilation started; auto stock fallback on next boot\n");
    }

    public void complete() throws IOException {
        if (Files.isSymbolicLink(marker)) throw new IOException("Unsafe sky recovery marker");
        Files.deleteIfExists(marker);
    }

    public Path marker() { return marker; }
}
