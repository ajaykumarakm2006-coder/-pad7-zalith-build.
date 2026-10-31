package org.pad7.prismanative;

import org.pad7.prismanative.pack.NativePack;
import org.pad7.prismanative.pack.NativePackLoader;

import java.nio.file.Path;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Legacy v0.3 source-provider API. Managed engine activation validates complete
 * native programs independently; a source lookup is never proof of GPU validity.
 */
public final class NativePackSource {
    private static final System.Logger LOG = System.getLogger("PrismaNative");
    private static final Set<String> STAGES = Set.of(NativePack.VERTEX_STAGE, NativePack.FRAGMENT_STAGE);
    private static volatile Map<String, String> snapshot;

    private NativePackSource() {}

    public static void initialize(Path gameDir) { loadOnce(gameDir); }

    private static Map<String, String> loadOnce(Path gameDir) {
        Map<String, String> current = snapshot;
        if (current != null) return current;
        synchronized (NativePackSource.class) {
            if (snapshot == null) {
                NativePackLoader.LoadResult result = NativePackLoader.load(gameDir);
                LOG.log(System.Logger.Level.INFO, result.message());
                snapshot = result.pack().map(NativePack::stages).orElse(Map.of());
            }
            return snapshot;
        }
    }

    public static String getOverride(Path gameDir, String path, String shaderName) {
        if (path == null || shaderName == null || !STAGES.contains(shaderName)) return null;
        if (!path.endsWith("/assets/vulkanmod/shaders/basic/")) return null;
        return loadOnce(gameDir).get(shaderName);
    }

    /** Preserve raw GLSL define values and insert after the actual version line. */
    public static String injectDefines(String source, List<String> defines) {
        if (defines == null || defines.isEmpty()) return source;
        int versionEnd = NativePackLoader.versionDirectiveEnd(source);
        if (versionEnd < 0) return source;
        StringBuilder macros = new StringBuilder();
        for (String item : defines) {
            if (item == null || item.indexOf('\n') >= 0 || item.indexOf('\r') >= 0) continue;
            String define = item.trim();
            if (!define.matches("[A-Za-z_][A-Za-z0-9_]*(?:\\([^\\r\\n]*\\))?(?:[ =].*)?")) continue;
            int equals = define.indexOf('=');
            if (equals >= 0 && define.substring(0, equals).matches("[A-Za-z_][A-Za-z0-9_]*")) {
                define = define.substring(0, equals) + " " + define.substring(equals + 1);
            }
            macros.append("#define ").append(define).append('\n');
        }
        String newline = versionEnd == source.length() && !source.endsWith("\n") ? "\n" : "";
        return source.substring(0, versionEnd) + newline + macros + source.substring(versionEnd);
    }
}
