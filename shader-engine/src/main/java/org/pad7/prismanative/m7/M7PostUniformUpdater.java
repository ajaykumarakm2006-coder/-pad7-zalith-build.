package org.pad7.prismanative.m7;

import net.minecraft.client.renderer.PostPass;
import com.mojang.blaze3d.buffers.GpuBuffer;
import com.mojang.blaze3d.buffers.Std140Builder;
import com.mojang.blaze3d.systems.RenderSystem;
import org.lwjgl.system.MemoryStack;
import java.nio.ByteBuffer;
import java.util.List;
import org.pad7.prismanative.mixin.M7PostPassAccess;

/**
 * Reuses existing PostChain uniform buffers and GPU command queue.
 * Only CPU snapshots are used; no mutable Minecraft world is accessed here.
 * Write commands are submitted before the corresponding fullscreen passes.
 */
public final class M7PostUniformUpdater {
    public static final String UNIFORM = "M7Scene";
    public static final int BYTES = 176;
    private M7PostUniformUpdater() {}

    public static int update(List<PostPass> passes, M7WorldSampler.Frame frame,
                             M7Options opts) {
        int updated = 0;
        try (MemoryStack stack = MemoryStack.stackPush()) {
            Std140Builder b = Std140Builder.onStack(stack, BYTES);
            b.putVec4(frame.sunU(), frame.sunV(), frame.sunStrength(), frame.rain());
            b.putVec4(frame.inWater(), frame.seconds(), frame.darkening(), opts.intensity());
            b.putVec4(opts.bloom() ? 1f : 0f, opts.sunRays() ? 1f : 0f,
                    opts.underwater() ? 1f : 0f, opts.localLights() ? 1f : 0f);
            b.putMat4f(frame.inverseViewProjection());
            for (int i = 0; i < 4; ++i) {
                if (i < frame.lights().size()) {
                    var light = frame.lights().get(i);
                    b.putVec4(light.x(), light.y(), light.z(), light.radius());
                } else b.putVec4(0, 0, 0, 0);
            }
            ByteBuffer data = b.get();
            if (data.remaining() != BYTES)
                throw new IllegalStateException("Unexpected std140 M7 scene size");
            for (PostPass pass : passes) {
                GpuBuffer ubo = ((M7PostPassAccess)pass).prismaNative$getCustomUniforms().get(UNIFORM);
                if (ubo == null) continue;
                if ((ubo.usage() & GpuBuffer.USAGE_COPY_DST) == 0 || ubo.size() < BYTES)
                    throw new IllegalStateException("M7 post uniform is not CPU-upload capable");
                RenderSystem.getDevice().createCommandEncoder()
                        .writeToBuffer(ubo.slice(0, BYTES), data.duplicate());
                updated++;
            }
        }
        return updated;
    }
}
