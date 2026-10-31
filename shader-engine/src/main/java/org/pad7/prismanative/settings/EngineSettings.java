package org.pad7.prismanative.settings;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.AtomicMoveNotSupportedException;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Objects;
import java.util.Properties;

/** The mod's own settings, independent of Minecraft options or launcher settings. */
public record EngineSettings(boolean enabled, String pack) {
    private static final int MAX_CONFIG_BYTES = 8192;

    public EngineSettings { pack = Objects.requireNonNull(pack, "pack"); }

    public record ReadResult(EngineSettings settings, String message) {}

    public static EngineSettings load(Path gameDir) { return read(gameDir).settings(); }

    public static ReadResult read(Path gameDir) {
        Path config = gameDir.resolve("config/prismanative.properties");
        try {
            if (!Files.exists(config, LinkOption.NOFOLLOW_LINKS)) {
                return new ReadResult(new EngineSettings(false, ""), "PrismaNative is disabled (no configuration)");
            }
            if (Files.isSymbolicLink(config) || !Files.isRegularFile(config, LinkOption.NOFOLLOW_LINKS)) {
                throw new IOException("Configuration must be a regular file, not a symbolic link");
            }
            byte[] bytes;
            try (InputStream input = Files.newInputStream(config)) {
                bytes = input.readNBytes(MAX_CONFIG_BYTES + 1);
            }
            if (bytes.length > MAX_CONFIG_BYTES) throw new IOException("Configuration exceeds 8 KiB");
            Properties properties = new Properties();
            properties.load(new ByteArrayInputStream(bytes));
            EngineSettings settings = new EngineSettings(
                    Boolean.parseBoolean(properties.getProperty("enabled", "false")),
                    properties.getProperty("pack", "").trim());
            return new ReadResult(settings, settings.enabled() ? "Native pack selected" : "PrismaNative is disabled");
        } catch (IOException | SecurityException | IllegalArgumentException failure) {
            return new ReadResult(new EngineSettings(false, ""),
                    "Configuration rejected; stock rendering retained: " + failure.getMessage());
        }
    }

    /** Atomically replace only config/prismanative.properties. */
    public void save(Path gameDir) throws IOException {
        if (!pack.isEmpty() && !validPackFilename(pack)) throw new IOException("Invalid native pack filename");
        if (enabled && pack.isEmpty()) throw new IOException("Select a pack before enabling PrismaNative");
        Path directory = gameDir.toRealPath().resolve("config");
        if (Files.isSymbolicLink(directory)) throw new IOException("Config directory cannot be a symbolic link");
        Files.createDirectories(directory);
        Path target = directory.resolve("prismanative.properties");
        if (Files.isSymbolicLink(target)) throw new IOException("Config file cannot be a symbolic link");
        Path temporary = Files.createTempFile(directory, "prismanative-", ".tmp");
        try {
            Properties properties = new Properties();
            properties.setProperty("enabled", Boolean.toString(enabled));
            properties.setProperty("pack", pack);
            try (OutputStream output = Files.newOutputStream(temporary)) {
                properties.store(output, "PrismaNative native terrain engine");
            }
            try {
                Files.move(temporary, target, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            } catch (AtomicMoveNotSupportedException ignored) {
                Files.move(temporary, target, StandardCopyOption.REPLACE_EXISTING);
            }
        } finally {
            Files.deleteIfExists(temporary);
        }
    }

    public static boolean validPackFilename(String name) {
        if (name == null || name.isEmpty() || name.length() > 120 || !name.equals(name.trim())
                || name.startsWith(".") || !name.toLowerCase(java.util.Locale.ROOT).endsWith(".zip")) return false;
        for (int index = 0; index < name.length(); index++) {
            char character = name.charAt(index);
            if (character < 32 || character == 127 || character == '/' || character == '\\' || character == ':') return false;
        }
        return true;
    }
}
