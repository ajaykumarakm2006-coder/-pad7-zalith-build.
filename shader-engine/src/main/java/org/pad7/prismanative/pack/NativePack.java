package org.pad7.prismanative.pack;

import java.util.Map;
import java.util.Objects;

/** Immutable CPU-side native source generation. This does not own GPU handles. */
public record NativePack(String name, String sha256, Map<String, String> stages,
                         Map<String, String> includes) {
    public static final String VERTEX_STAGE = "terrain/terrain.vsh";
    public static final String FRAGMENT_STAGE = "terrain/terrain.fsh";
    public static final String CLOUD_VERTEX_STAGE = "clouds/clouds.vsh";
    public static final String CLOUD_FRAGMENT_STAGE = "clouds/clouds.fsh";
    public static final String STAGE_PREFIX = "shaders/basic/";

    public NativePack {
        Objects.requireNonNull(name, "name");
        Objects.requireNonNull(sha256, "sha256");
        stages = Map.copyOf(stages);
        includes = Map.copyOf(includes);
        if (stages.containsKey(CLOUD_VERTEX_STAGE) != stages.containsKey(CLOUD_FRAGMENT_STAGE)) {
            throw new IllegalArgumentException("Cloud shader stages must be supplied together");
        }
        if (!stages.containsKey(VERTEX_STAGE) || !stages.containsKey(FRAGMENT_STAGE)) {
            throw new IllegalArgumentException("A native terrain pack requires both stages");
        }
    }

    public String vertexSource() { return stages.get(VERTEX_STAGE); }
    public String fragmentSource() { return stages.get(FRAGMENT_STAGE); }
    public boolean hasClouds() { return stages.containsKey(CLOUD_VERTEX_STAGE); }
    public String cloudVertexSource() { return stages.get(CLOUD_VERTEX_STAGE); }
    public String cloudFragmentSource() { return stages.get(CLOUD_FRAGMENT_STAGE); }
}
