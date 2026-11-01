package org.pad7.prismanative.post;
import org.junit.jupiter.api.Test;
import static org.junit.jupiter.api.Assertions.*;
class M6BloomResourcesTest {
 @Test void hasBothMobileChains() {
   assertNotNull(getClass().getResource("/assets/prismanative/post_effect/mobile_bloom_m6_lite.json"));
   assertNotNull(getClass().getResource("/assets/prismanative/post_effect/mobile_bloom_m6_balanced.json"));
   assertNotNull(getClass().getResource("/assets/prismanative/shaders/post/bloom_compact_blur.fsh"));
 }
}
