package org.pad7.prismanative.backend.vulkanmod;

import net.vulkanmod.vulkan.device.DeviceManager;
import net.vulkanmod.vulkan.shader.GraphicsPipeline;
import net.vulkanmod.vulkan.shader.Pipeline;
import org.lwjgl.system.MemoryUtil;

import java.lang.reflect.Field;
import java.nio.Buffer;
import java.nio.IntBuffer;
import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;

import static org.lwjgl.vulkan.VK10.*;

/**
 * A narrowly scoped unwind for VulkanMod's otherwise non-transactional pipeline
 * constructor. Hooks merely record allocations during our factory call. Stock
 * pipeline construction outside this thread-local scope is untouched.
 */
public final class PipelineConstructionScope implements AutoCloseable {
    private static final ThreadLocal<PipelineConstructionScope> CURRENT = new ThreadLocal<>();
    private final Map<Object, Runnable> buffers = new IdentityHashMap<>();
    private final List<Object> descriptorSets = new ArrayList<>();
    private GraphicsPipeline pipeline;
    private boolean finished;

    private PipelineConstructionScope() {}

    static PipelineConstructionScope begin() {
        if (CURRENT.get() != null) throw new IllegalStateException("Nested PrismaNative pipeline construction");
        PipelineConstructionScope scope = new PipelineConstructionScope();
        CURRENT.set(scope);
        return scope;
    }

    public static void capturePipeline(Pipeline candidate) {
        PipelineConstructionScope scope = CURRENT.get();
        if (scope != null && candidate instanceof GraphicsPipeline graphics) scope.pipeline = graphics;
    }

    public static void track(Object allocation, Runnable release) {
        PipelineConstructionScope scope = CURRENT.get();
        if (scope != null && allocation != null) scope.buffers.put(allocation, release);
    }

    public static void releaseTemporary(Buffer allocation) {
        PipelineConstructionScope scope = CURRENT.get();
        if (scope != null) scope.buffers.remove(allocation);
        MemoryUtil.memFree(allocation);
    }

    public static void captureDescriptorSets(Object sets) {
        PipelineConstructionScope scope = CURRENT.get();
        if (scope == null) return;
        scope.descriptorSets.add(sets);
        IntBuffer offsets = (IntBuffer) read(sets, "dynamicOffsets");
        track(offsets, () -> MemoryUtil.memFree(offsets));
    }

    void commit() {
        finished = true;
        buffers.clear();
        descriptorSets.clear();
    }

    void abort(Throwable failure) {
        if (finished) return;
        finished = true;
        // A DescriptorSets constructor may throw before its array slot is assigned.
        for (Object sets : descriptorSets) {
            attempt(failure, () -> {
                long pool = (long) read(sets, "descriptorPool");
                if (pool != VK_NULL_HANDLE) vkDestroyDescriptorPool(DeviceManager.vkDevice, pool, null);
                writeLong(sets, "descriptorPool", VK_NULL_HANDLE);
            });
        }
        if (pipeline != null) {
            attempt(failure, () -> {
                @SuppressWarnings("unchecked")
                Map<Object, Long> variants = (Map<Object, Long>) read(pipeline, "graphicsPipelines");
                for (Long handle : variants.values()) {
                    if (handle != VK_NULL_HANDLE) vkDestroyPipeline(DeviceManager.vkDevice, handle, null);
                }
                variants.clear();
            });
            destroyField(failure, "vertShaderModule", handle -> vkDestroyShaderModule(DeviceManager.vkDevice, handle, null));
            destroyField(failure, "fragShaderModule", handle -> vkDestroyShaderModule(DeviceManager.vkDevice, handle, null));
            destroyField(failure, "pipelineLayout", handle -> vkDestroyPipelineLayout(DeviceManager.vkDevice, handle, null));
            destroyField(failure, "descriptorSetLayout", handle -> vkDestroyDescriptorSetLayout(DeviceManager.vkDevice, handle, null));
            attempt(failure, () -> {
                @SuppressWarnings("unchecked")
                List<Pipeline> all = (List<Pipeline>) readStatic(Pipeline.class, "PIPELINES");
                all.remove(pipeline);
            });
        }
        for (Runnable release : buffers.values()) attempt(failure, release);
        buffers.clear();
        descriptorSets.clear();
    }

    private void destroyField(Throwable failure, String field, java.util.function.LongConsumer destroy) {
        attempt(failure, () -> {
            long handle = (long) read(pipeline, field);
            if (handle != VK_NULL_HANDLE) destroy.accept(handle);
            writeLong(pipeline, field, VK_NULL_HANDLE);
        });
    }

    private static void attempt(Throwable primary, Runnable action) {
        try { action.run(); }
        catch (RuntimeException | LinkageError secondary) { primary.addSuppressed(secondary); }
    }

    private static Field field(Class<?> type, String name) {
        for (Class<?> current = type; current != null; current = current.getSuperclass()) {
            try {
                Field field = current.getDeclaredField(name);
                field.setAccessible(true);
                return field;
            } catch (NoSuchFieldException ignored) { /* Look in Pipeline base class. */ }
        }
        throw new IllegalStateException("Certified renderer field disappeared: " + name);
    }

    private static Object read(Object owner, String name) {
        try { return field(owner.getClass(), name).get(owner); }
        catch (IllegalAccessException error) { throw new IllegalStateException(error); }
    }

    private static Object readStatic(Class<?> owner, String name) {
        try { return field(owner, name).get(null); }
        catch (IllegalAccessException error) { throw new IllegalStateException(error); }
    }

    private static void writeLong(Object owner, String name, long value) {
        try { field(owner.getClass(), name).setLong(owner, value); }
        catch (IllegalAccessException error) { throw new IllegalStateException(error); }
    }

    @Override public void close() { CURRENT.remove(); }
}
