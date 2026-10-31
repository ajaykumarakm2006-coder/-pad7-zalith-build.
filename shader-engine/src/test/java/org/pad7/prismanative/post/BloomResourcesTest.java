package org.pad7.prismanative.post;

import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import org.junit.jupiter.api.Test;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import static org.junit.jupiter.api.Assertions.*;

class BloomResourcesTest {
    @Test void hasMobileBudgetAndPreservesOriginalSceneAtNativeResolution() throws Exception {
        String asset = "assets/prismanative/post_effect/mobile_bloom.json";
        try (var input = getClass().getClassLoader().getResourceAsStream(asset)) {
            assertNotNull(input, asset);
            JsonObject chain = JsonParser.parseReader(new InputStreamReader(input, StandardCharsets.UTF_8))
                    .getAsJsonObject();
            assertEquals(800, chain.getAsJsonObject("targets").getAsJsonObject("glow_a").get("width").getAsInt());
            assertEquals(534, chain.getAsJsonObject("targets").getAsJsonObject("glow_b").get("height").getAsInt());
            var passes = chain.getAsJsonArray("passes");
            assertEquals(5, passes.size());
            assertEquals("prismanative:post/bloom_bright",
                    passes.get(0).getAsJsonObject().get("fragment_shader").getAsString());
            assertEquals("composite", passes.get(3).getAsJsonObject().get("output").getAsString());
            assertEquals("minecraft:main", passes.get(4).getAsJsonObject().get("output").getAsString());
            assertEquals("minecraft:main", passes.get(3).getAsJsonObject()
                    .getAsJsonArray("inputs").get(0).getAsJsonObject().get("target").getAsString());
            assertEquals("glow_a", passes.get(3).getAsJsonObject()
                    .getAsJsonArray("inputs").get(1).getAsJsonObject().get("target").getAsString());
        }
        for (String name : new String[]{"bloom_bright", "bloom_blur", "bloom_composite"}) {
            assertNotNull(getClass().getClassLoader().getResourceAsStream(
                    "assets/prismanative/shaders/post/" + name + ".fsh"));
        }
    }
}
