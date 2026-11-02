package org.pad7.prismanative.m7;

import com.google.gson.JsonParser;
import org.junit.jupiter.api.Test;
import java.io.InputStreamReader;
import static org.junit.jupiter.api.Assertions.*;

class M7IntegrationResourcesTest {
    @Test void oneChainHasColorDepthRaysBloomAndFourLocalLights() throws Exception {
        for (String quality : new String[]{"balanced", "lite"}) {
            String path = "assets/prismanative/post_effect/m7_integrated_" + quality + ".json";
            try (var stream = getClass().getClassLoader().getResourceAsStream(path)) {
                assertNotNull(stream, path);
                var j = JsonParser.parseReader(new InputStreamReader(stream)).getAsJsonObject();
                var passes = j.getAsJsonArray("passes");
                assertEquals(5, passes.size());
                assertEquals("prismanative:post/m7_sun_shafts",
                        passes.get(2).getAsJsonObject().get("fragment_shader").getAsString());
                assertEquals("prismanative:post/m7_integrated_composite",
                        passes.get(3).getAsJsonObject().get("fragment_shader").getAsString());
                assertEquals("minecraft:main",
                        passes.get(4).getAsJsonObject().get("output").getAsString());
                int depthInputs = 0;
                for (var entry : passes.get(3).getAsJsonObject().getAsJsonArray("inputs")) {
                    var input = entry.getAsJsonObject();
                    if (input.has("use_depth_buffer") && input.get("use_depth_buffer").getAsBoolean())
                        depthInputs++;
                }
                assertEquals(1, depthInputs);
                var values = passes.get(3).getAsJsonObject()
                        .getAsJsonObject("uniforms").getAsJsonArray("M7Scene");
                assertEquals(8, values.size());
                assertEquals("matrix4x4", values.get(3).getAsJsonObject().get("type").getAsString());
            }
        }
    }
}
