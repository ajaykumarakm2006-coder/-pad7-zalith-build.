package pad7.bridge;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.List;
import net.fabricmc.loader.api.FabricLoader;
import net.fabricmc.loader.api.entrypoint.PreLaunchEntrypoint;

/** One-time native Vulkan preference helper, NOT a VulkanMod port. */
public final class Pad7VulkanPreference implements PreLaunchEntrypoint {
  private static final String KEY = "preferredGraphicsBackend:";
  private static final String VULKAN = KEY + "\"vulkan\"";

  @Override public void onPreLaunch() {
    Path dir = FabricLoader.getInstance().getGameDir();
    Path options = dir.resolve("options.txt");
    Path marker = dir.resolve(".pad7-native-vulkan-once");
    Path backup = dir.resolve("options.pad7-vulkan-original.bak");
    try {
      if (Files.exists(marker)) {
        System.out.println("[Pad7 Native Vulkan Bridge] One-time Vulkan request already completed.");
        return;
      }
      if (!Files.isRegularFile(options)) {
        System.out.println("[Pad7 Native Vulkan Bridge] No options.txt yet; relaunch after first normal start.");
        return;
      }
      List<String> revised = new ArrayList<>();
      boolean found = false;
      for (String line : Files.readAllLines(options, StandardCharsets.UTF_8)) {
        if (line.startsWith(KEY)) {
          if (!found) revised.add(VULKAN);
          found = true;
        } else revised.add(line);
      }
      if (!found) revised.add(VULKAN);
      Files.copy(options, backup);
      Files.writeString(marker, "Requested vanilla Vulkan once. Delete this marker to retry.\n",
          StandardCharsets.UTF_8, StandardOpenOption.CREATE_NEW, StandardOpenOption.WRITE);
      Path replacement = Files.createTempFile(dir, "options.pad7-vulkan-", ".tmp");
      try {
        Files.write(replacement, revised, StandardCharsets.UTF_8);
        Files.move(replacement, options, StandardCopyOption.REPLACE_EXISTING);
        System.out.println("[Pad7 Native Vulkan Bridge] Requested native Vulkan. Backup: " + backup);
      } finally { Files.deleteIfExists(replacement); }
    } catch (IOException | SecurityException ex) {
      System.err.println("[Pad7 Native Vulkan Bridge] Could not update graphics preference: " + ex);
    }
  }
}
