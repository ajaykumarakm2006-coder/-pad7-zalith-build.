package org.pad7.prismanative.backend.vulkanmod;

import org.junit.jupiter.api.Test;
import org.objectweb.asm.ClassReader;
import org.objectweb.asm.tree.AnnotationNode;
import org.objectweb.asm.tree.ClassNode;
import org.objectweb.asm.tree.MethodInsnNode;
import org.objectweb.asm.tree.MethodNode;

import java.io.InputStream;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.ZipFile;

import static org.junit.jupiter.api.Assertions.*;

/** Verify injection targets against the actual hash-pinned binary, without initializing it. */
class PinnedMixinContractTest {
    private static final List<String> MIXINS = List.of(
            "PipelineManagerMixin", "RendererLifecycleMixin", "PipelineConstructionMixin",
            "DescriptorSetsConstructionMixin", "GraphicsPipelineAllocationMixin");

    @Test void pinnedArtifactAndEveryInjectionSiteAgree() throws Exception {
        String artifact = System.getProperty("prismanative.vulkanmodJar");
        assertNotNull(artifact, "Gradle must supply the verified raw VulkanMod artifact");
        var certified = VulkanModAbi.inspect(Path.of(artifact));
        assertTrue(certified.supported(), certified.reason());
        try (ZipFile zip = new ZipFile(artifact)) {
            verifySites(name -> {
                try (var input = zip.getInputStream(zip.getEntry(name + ".class"))) {
                    return input.readAllBytes();
                } catch (java.io.IOException e) { throw new java.io.UncheckedIOException(e); }
            });
        }
    }

    static void verifySites(java.util.function.Function<String, byte[]> classes) throws Exception {
        int checks = 0;
        {
            for (String simpleName : MIXINS) {
                String mixinPath = "org/pad7/prismanative/mixin/" + simpleName + ".class";
                ClassNode mixin;
                try (InputStream input = PinnedMixinContractTest.class.getClassLoader().getResourceAsStream(mixinPath)) {
                    assertNotNull(input, mixinPath);
                    mixin = node(input.readAllBytes());
                }
                AnnotationNode annotation = annotations(mixin.visibleAnnotations, mixin.invisibleAnnotations).stream()
                        .filter(a -> a.desc.equals("Lorg/spongepowered/asm/mixin/Mixin;")).findFirst().orElseThrow();
                @SuppressWarnings("unchecked")
                List<String> targets = (List<String>) value(annotation, "targets");
                assertEquals(1, targets.size());
                String targetPath = targets.getFirst().replace('.', '/');
                ClassNode target = node(classes.apply(targetPath));
                for (MethodNode handler : mixin.methods) {
                    for (AnnotationNode injection : annotations(handler.visibleAnnotations, handler.invisibleAnnotations)) {
                        if (!injection.desc.equals("Lorg/spongepowered/asm/mixin/injection/Inject;")
                                && !injection.desc.equals("Lorg/spongepowered/asm/mixin/injection/Redirect;")) continue;
                        @SuppressWarnings("unchecked")
                        List<String> selectors = (List<String>) value(injection, "method");
                        Object at = value(injection, "at");
                        @SuppressWarnings("unchecked")
                        List<AnnotationNode> positions = at instanceof AnnotationNode position
                                ? List.of(position) : (List<AnnotationNode>) at;
                        for (String selector : selectors) {
                            List<MethodNode> matching = target.methods.stream().filter(method ->
                                    selector.equals(method.name + method.desc) || selector.equals(method.name)).toList();
                            assertEquals(1, matching.size(), simpleName + " target must be unambiguous: " + selector);
                            for (AnnotationNode position : positions) {
                                if (!"INVOKE".equals(value(position, "value"))) continue;
                                String invoke = (String) value(position, "target");
                                int ownerEnd = invoke.indexOf(';');
                                String owner = invoke.substring(1, ownerEnd);
                                String methodAndDescriptor = invoke.substring(ownerEnd + 1);
                                long count = java.util.stream.StreamSupport.stream(matching.getFirst().instructions.spliterator(), false)
                                        .filter(instruction -> instruction instanceof MethodInsnNode call
                                                && owner.equals(call.owner)
                                                && methodAndDescriptor.equals(call.name + call.desc)).count();
                                assertEquals(1, count, simpleName + " exact invocation must exist once: " + invoke);
                            }
                            checks++;
                        }
                    }
                }
            }
        }
        assertTrue(checks >= 10, "All current lifecycle, draw and allocation hooks must be inspected");
    }

    private static ClassNode node(byte[] bytes) {
        ClassNode node = new ClassNode();
        new ClassReader(bytes).accept(node, ClassReader.SKIP_DEBUG | ClassReader.SKIP_FRAMES);
        return node;
    }

    @SafeVarargs private static List<AnnotationNode> annotations(List<AnnotationNode>... lists) {
        List<AnnotationNode> result = new ArrayList<>();
        for (List<AnnotationNode> list : lists) if (list != null) result.addAll(list);
        return result;
    }

    private static Object value(AnnotationNode node, String name) {
        if (node.values == null) return null;
        for (int i = 0; i < node.values.size(); i += 2) {
            if (name.equals(node.values.get(i))) return node.values.get(i + 1);
        }
        return null;
    }
}
