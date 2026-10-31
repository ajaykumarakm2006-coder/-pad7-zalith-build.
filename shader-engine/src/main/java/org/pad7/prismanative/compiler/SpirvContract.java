package org.pad7.prismanative.compiler;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Narrow, dependency-free reflection of the native VulkanMod terrain contract.
 * This is an ABI guard for shaderc output, not a replacement for spirv-val or
 * driver validation. Unsupported interfaces are rejected before GPU allocation.
 */
public final class SpirvContract {
    private static final int MAGIC = 0x07230203;
    private static final int MAX_BYTES = 8 * 1024 * 1024;
    private static final int MAX_IDS = 1_000_000;
    private static final int MAX_TYPE_DEPTH = 32;
    private static final int UNIFORM_CONSTANT = 0, INPUT = 1, UNIFORM = 2, OUTPUT = 3, PUSH_CONSTANT = 9;
    private static final int BLOCK = 2, ARRAY_STRIDE = 6, MATRIX_STRIDE = 7, BUILTIN = 11,
            FLAT = 14, LOCATION = 30, INDEX = 32, BINDING = 33, SET = 34, OFFSET = 35;

    public record InterfaceValue(int location, String type, boolean flat, boolean noPerspective) {}
    public record Descriptor(int binding, String kind, String layout) {}
    public record Reflection(ShaderCompiler.Stage stage, Map<Integer, InterfaceValue> inputs,
                             Map<Integer, InterfaceValue> outputs, Map<Integer, Descriptor> descriptors,
                             int pushConstantBytes) {
        public Reflection {
            inputs = Map.copyOf(inputs);
            outputs = Map.copyOf(outputs);
            descriptors = Map.copyOf(descriptors);
        }
    }

    private SpirvContract() {}

    public static void validateTerrain(byte[] vertex, byte[] fragment) {
        Reflection v = reflect(vertex, ShaderCompiler.Stage.VERTEX);
        Reflection f = reflect(fragment, ShaderCompiler.Stage.FRAGMENT);
        Map<Integer, String> expectedInputs = Map.of(0, "i32x4", 1, "u32x2", 2, "u32");
        if (!v.inputs.keySet().equals(expectedInputs.keySet())) {
            fail("terrain vertex inputs must be locations 0, 1 and 2 for the 16-byte compressed format");
        }
        expectedInputs.forEach((location, type) -> {
            if (!v.inputs.get(location).type.equals(type)) fail("terrain vertex input " + location + " must be " + type);
        });
        if (f.outputs.size() != 1 || !f.outputs.containsKey(0) || !f.outputs.get(0).type.equals("f32x4")) {
            fail("terrain fragment output must be exactly location 0 vec4");
        }
        f.inputs.forEach((location, input) -> {
            InterfaceValue output = v.outputs.get(location);
            if (output == null || !input.equals(output)) {
                fail("vertex/fragment interface mismatch at location " + location);
            }
        });
        for (int required : new int[]{0, 2, 4}) {
            if (!v.descriptors.containsKey(required)) fail("terrain vertex stage missing binding " + required);
        }
        for (int required : new int[]{1, 3}) {
            if (!f.descriptors.containsKey(required)) fail("terrain fragment stage missing binding " + required);
        }
        if (v.pushConstantBytes != 12 || f.pushConstantBytes != 0) {
            fail("terrain push constants must be a vertex-only vec3 ModelOffset at byte 0");
        }
        v.descriptors.forEach((binding, descriptor) -> {
            Descriptor other = f.descriptors.get(binding);
            if (other != null && !descriptor.equals(other)) fail("descriptor mismatch across stages at binding " + binding);
        });
    }

    /**
     * Independent native cloud pipeline contract: POSITION_COLOR vertices,
     * cloud MVP/model offset and the VulkanMod fog/color uniform block.
     * It is not compatible with the compressed-terrain pipeline.
     */
    public static void validateClouds(byte[] vertex, byte[] fragment) {
        Reflection v = reflectClouds(vertex, ShaderCompiler.Stage.VERTEX);
        Reflection f = reflectClouds(fragment, ShaderCompiler.Stage.FRAGMENT);
        Map<Integer, String> expectedInputs = Map.of(0, "f32x3", 1, "f32x4");
        if (!v.inputs.keySet().equals(expectedInputs.keySet())) {
            fail("cloud vertex inputs require POSITION_COLOR locations 0 vec3 and 1 vec4");
        }
        expectedInputs.forEach((location, type) -> {
            if (!v.inputs.get(location).type.equals(type)) fail("invalid cloud vertex input " + location);
        });
        if (f.outputs.size() != 1 || !f.outputs.containsKey(0)
                || !f.outputs.get(0).type.equals("f32x4")) {
            fail("cloud fragment output must be one vec4 color at location 0");
        }
        f.inputs.forEach((location, input) -> {
            if (!input.equals(v.outputs.get(location))) fail("cloud stage varying mismatch at " + location);
        });
        if (!v.descriptors.keySet().equals(Set.of(0, 1))
                || !f.descriptors.keySet().equals(Set.of(1))) {
            fail("cloud descriptors must be vertex UBOs 0/1 and fragment UBO 1");
        }
        if (!v.descriptors.get(1).equals(f.descriptors.get(1))) {
            fail("cloud shared UBO1 differs between shader stages");
        }
        if (v.pushConstantBytes != 0 || f.pushConstantBytes != 0) {
            fail("cloud pipeline has no push constants");
        }
    }

    private static Reflection reflectClouds(byte[] bytes, ShaderCompiler.Stage expectedStage) {
        return new Module(bytes, expectedStage, true).reflect();
    }

    public static Reflection reflect(byte[] bytes, ShaderCompiler.Stage expectedStage) {
        return new Module(bytes, expectedStage, false).reflect();
    }

    /** Heap SPIR-V is converted explicitly; no released shaderc result is retained. */
    public static ByteBuffer directBuffer(byte[] bytes) {
        ByteBuffer result = ByteBuffer.allocateDirect(bytes.length).order(ByteOrder.nativeOrder());
        result.put(bytes).flip();
        return result;
    }

    private record Type(int opcode, int[] operands) {}
    private record Variable(int pointerType, int storage) {}
    private record Member(int struct, int member) {}

    private static final class Module {
        private final ShaderCompiler.Stage stage;
        private final boolean clouds;
        private final Map<Integer, Type> types = new HashMap<>();
        private final Map<Integer, Variable> variables = new LinkedHashMap<>();
        private final Map<Integer, Long> constants = new HashMap<>();
        private final Map<Integer, Map<Integer, int[]>> decorations = new HashMap<>();
        private final Map<Member, Map<Integer, int[]>> memberDecorations = new HashMap<>();
        private final Set<Integer> interfaceIds = new HashSet<>();
        private final int bound;
        private int entryCount;

        private Module(byte[] bytes, ShaderCompiler.Stage expectedStage, boolean clouds) {
            stage = expectedStage;
            this.clouds = clouds;
            if (bytes == null || bytes.length < 20 || bytes.length > MAX_BYTES || (bytes.length & 3) != 0) {
                throw new ShaderCompilationException("Invalid SPIR-V byte length");
            }
            ByteBuffer data = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
            int[] words = new int[bytes.length / 4];
            data.asIntBuffer().get(words);
            if (words[0] != MAGIC || words[4] != 0) fail("invalid SPIR-V header");
            if (Integer.compareUnsigned(words[1], 0x00010000) < 0 || Integer.compareUnsigned(words[1], 0x00010500) > 0) {
                fail("SPIR-V version must be 1.0 through 1.5 (Vulkan 1.2 target)");
            }
            bound = words[3];
            if (bound <= 1 || bound > MAX_IDS) fail("invalid SPIR-V ID bound");
            for (int cursor = 5; cursor < words.length;) {
                int count = words[cursor] >>> 16;
                int opcode = words[cursor] & 0xffff;
                if (count == 0 || count > words.length - cursor) fail("truncated SPIR-V instruction at word " + cursor);
                int[] operands = Arrays.copyOfRange(words, cursor + 1, cursor + count);
                parse(opcode, operands);
                cursor += count;
            }
            if (entryCount != 1) fail("exactly one main entry point is required");
        }

        private void parse(int opcode, int[] operands) {
            switch (opcode) {
                case 10 -> fail("SPIR-V extensions are outside the initial terrain ABI"); // OpExtension
                case 15 -> { // OpEntryPoint
                    need(operands, 3);
                    int expected = stage == ShaderCompiler.Stage.VERTEX ? 0 : 4;
                    if (operands[0] != expected) fail("wrong SPIR-V execution model for " + stage);
                    id(operands[1]);
                    int end = stringEnd(operands, 2);
                    if (!literalString(operands, 2, end).equals("main")) fail("entry point must be main");
                    for (int i = end; i < operands.length; i++) interfaceIds.add(id(operands[i]));
                    entryCount++;
                }
                case 17 -> { // OpCapability: no device-extension capability is presumed enabled.
                    need(operands, 1);
                    if (operands[0] != 1 && operands[0] != 0) fail("unsupported SPIR-V capability " + operands[0]);
                }
                case 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 32 -> {
                    need(operands, 1);
                    int resultId = id(operands[0]);
                    if (types.put(resultId, new Type(opcode, Arrays.copyOfRange(operands, 1, operands.length))) != null) {
                        fail("duplicate SPIR-V type ID");
                    }
                }
                case 43 -> { // OpConstant, array lengths must be ordinary scalar constants.
                    need(operands, 3);
                    if (operands.length == 3) constants.put(id(operands[1]), Integer.toUnsignedLong(operands[2]));
                }
                case 59 -> {
                    need(operands, 3);
                    if (variables.put(id(operands[1]), new Variable(id(operands[0]), operands[2])) != null) fail("duplicate SPIR-V variable ID");
                }
                case 71 -> {
                    need(operands, 2);
                    putDecoration(decorations.computeIfAbsent(id(operands[0]), ignored -> new HashMap<>()),
                            operands[1], Arrays.copyOfRange(operands, 2, operands.length));
                }
                case 72 -> {
                    need(operands, 3);
                    if (operands[1] < 0 || operands[1] > 4096) fail("invalid struct member index");
                    putDecoration(memberDecorations.computeIfAbsent(new Member(id(operands[0]), operands[1]), ignored -> new HashMap<>()),
                            operands[2], Arrays.copyOfRange(operands, 3, operands.length));
                }
                default -> { /* Function bodies stay the shader compiler/spirv-val's responsibility. */ }
            }
        }

        private void putDecoration(Map<Integer, int[]> target, int kind, int[] value) {
            if (kind == 1) fail("specialization constants are not supported by the initial terrain ABI");
            int[] previous = target.putIfAbsent(kind, value);
            if (previous != null && !Arrays.equals(previous, value)) fail("conflicting SPIR-V decoration " + kind);
        }

        private Reflection reflect() {
            Map<Integer, InterfaceValue> inputs = new HashMap<>();
            Map<Integer, InterfaceValue> outputs = new HashMap<>();
            Map<Integer, Descriptor> descriptors = new HashMap<>();
            int pushSize = 0;
            for (Map.Entry<Integer, Variable> entry : variables.entrySet()) {
                int variableId = entry.getKey();
                Variable variable = entry.getValue();
                Type pointer = type(variable.pointerType, 32);
                need(pointer.operands, 2);
                if (pointer.operands[0] != variable.storage) fail("pointer/variable storage mismatch");
                int pointee = id(pointer.operands[1]);
                Map<Integer, int[]> decorate = decorations.getOrDefault(variableId, Map.of());
                switch (variable.storage) {
                    case INPUT, OUTPUT -> {
                        if (!interfaceIds.contains(variableId)) continue;
                        if (decorate.containsKey(BUILTIN) || builtInStruct(pointee)) {
                            if (stage == ShaderCompiler.Stage.FRAGMENT && variable.storage == OUTPUT) {
                                fail("fragment depth/sample-mask output is outside the colour-only terrain ABI");
                            }
                            continue;
                        }
                        int location = value(decorate, LOCATION, "interface location");
                        if (location < 0 || location > 31) fail("interface location outside 0..31");
                        if (decorate.containsKey(INDEX) && value(decorate, INDEX, "output index") != 0) fail("dual-source blending is unsupported");
                        if (decorate.containsKey(31) || decorate.containsKey(16) || decorate.containsKey(17)) {
                            fail("component-packed, centroid and sample-qualified interfaces are outside the initial terrain ABI");
                        }
                        String signature = signature(pointee, 0);
                        if (signature.contains("[") || signature.startsWith("mat") || signature.startsWith("struct")) {
                            fail("initial terrain varyings must be scalar/vector types");
                        }
                        InterfaceValue reflected = new InterfaceValue(location, signature,
                                decorate.containsKey(FLAT), decorate.containsKey(13));
                        Map<Integer, InterfaceValue> target = variable.storage == INPUT ? inputs : outputs;
                        if (target.put(location, reflected) != null) fail("duplicate interface location " + location);
                    }
                    case UNIFORM, UNIFORM_CONSTANT -> {
                        if (value(decorate, SET, "descriptor set") != 0) fail("only descriptor set 0 is supported");
                        int binding = value(decorate, BINDING, "descriptor binding");
                        Descriptor descriptor = descriptor(binding, variable.storage, pointee);
                        if (descriptors.put(binding, descriptor) != null) fail("duplicate descriptor binding " + binding);
                    }
                    case PUSH_CONSTANT -> {
                        if (pushSize != 0) fail("multiple push-constant blocks are unsupported");
                        Type structure = type(pointee, 30);
                        if (structure.operands.length != 1 || !signature(structure.operands[0], 0).equals("f32x3") || memberValue(pointee, 0, OFFSET) != 0) {
                            fail("push constants must contain only vec3 ModelOffset at byte 0");
                        }
                        pushSize = 12;
                    }
                    case 6, 7 -> { /* Private and Function variables do not cross the rendering ABI. */ }
                    default -> fail("unsupported shader variable storage class " + variable.storage);
                }
            }
            return new Reflection(stage, inputs, outputs, descriptors, pushSize);
        }

        private Descriptor descriptor(int binding, int storage, int pointee) {
            if (clouds) {
                if (binding < 0 || binding > 1) fail("cloud descriptors are restricted to bindings 0 and 1");
            } else if (binding < 0 || binding > 4) {
                fail("terrain descriptors are restricted to bindings 0..4");
            }
            if (binding <= 2) {
                if (storage != UNIFORM) fail("binding " + binding + " must be a uniform buffer");
                if (stage == ShaderCompiler.Stage.FRAGMENT && binding != 1) fail("UBO " + binding + " has vertex-only visibility");
                Type structure = type(pointee, 30);
                if (!decorations.getOrDefault(pointee, Map.of()).containsKey(BLOCK)) fail("uniform structure lacks Block decoration");
                if (clouds) {
                    switch (binding) {
                        case 0 -> validateMembers(pointee, structure,
                                new String[]{"mat4<f32x4>", "f32x3"}, new int[]{0, 64});
                        case 1 -> validateMembers(pointee, structure,
                                new String[]{"f32x4", "f32"}, new int[]{0, 16});
                        default -> throw new AssertionError();
                    }
                } else {
                    switch (binding) {
                        case 0 -> validateMembers(pointee, structure,
                                new String[]{"mat4<f32x4>", "i32"}, new int[]{0, 64});
                        case 1 -> validateMembers(pointee, structure,
                                new String[]{"f32x4", "f32", "f32", "f32", "f32", "f32", "f32", "f32", "i32x2", "f32x2", "i32"},
                                new int[]{0, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64});
                        case 2 -> validateMembers(pointee, structure,
                                new String[]{"i32x4[128;stride=16]", "f32x4[128;stride=16]"}, new int[]{0, 2048});
                        default -> throw new AssertionError();
                    }
                }
                List<String> members = new ArrayList<>();
                for (int i = 0; i < structure.operands.length; i++) {
                    members.add(memberValue(pointee, i, OFFSET) + ":" + signature(structure.operands[i], 0));
                }
                return new Descriptor(binding, "uniform-buffer", String.join(",", members));
            }
            if (storage != UNIFORM_CONSTANT) fail("binding " + binding + " must be a combined image sampler");
            Type sampled = type(pointee, 27);
            need(sampled.operands, 1);
            Type image = type(sampled.operands[0], 25);
            need(image.operands, 7);
            if (!signature(image.operands[0], 0).equals("f32") || image.operands[1] != 1 || image.operands[2] != 0
                    || image.operands[3] != 0 || image.operands[4] != 0 || image.operands[5] != 1 || image.operands[6] != 0) {
                fail("binding " + binding + " must be a non-array, non-MS floating sampler2D");
            }
            return new Descriptor(binding, "combined-image-sampler", "sampler2D");
        }

        private void validateMembers(int structId, Type structure, String[] expected, int[] offsets) {
            if (structure.operands.length != expected.length) fail("uniform block has unexpected member count");
            for (int i = 0; i < expected.length; i++) {
                String actual = signature(structure.operands[i], 0);
                if (!actual.equals(expected[i]) || memberValue(structId, i, OFFSET) != offsets[i]) {
                    fail("uniform block member " + i + " must be " + expected[i] + " at byte " + offsets[i]);
                }
                if (expected[i].startsWith("mat")) {
                    Map<Integer, int[]> member = memberDecorations.getOrDefault(new Member(structId, i), Map.of());
                    if (memberValue(structId, i, MATRIX_STRIDE) != 16 || !member.containsKey(5) || member.containsKey(4)) {
                        fail("terrain MVP must use column-major mat4 with MatrixStride 16");
                    }
                }
            }
        }

        private boolean builtInStruct(int id) {
            Type type = types.get(id);
            if (type == null || type.opcode != 30 || type.operands.length == 0) return false;
            for (int i = 0; i < type.operands.length; i++) {
                if (!memberDecorations.getOrDefault(new Member(id, i), Map.of()).containsKey(BUILTIN)) return false;
            }
            return true;
        }

        private String signature(int id, int depth) {
            if (depth >= MAX_TYPE_DEPTH) fail("cyclic or excessively nested SPIR-V type");
            Type type = types.get(id(id));
            if (type == null) throw new ShaderCompilationException("Missing SPIR-V type " + id);
            int[] o = type.operands;
            return switch (type.opcode) {
                case 21 -> {
                    need(o, 2);
                    if (o[0] != 32 || (o[1] != 0 && o[1] != 1)) throw new ShaderCompilationException("Only 32-bit integer ABI values are supported");
                    yield o[1] == 1 ? "i32" : "u32";
                }
                case 22 -> {
                    need(o, 1);
                    if (o[0] != 32) throw new ShaderCompilationException("Only float32 ABI values are supported");
                    yield "f32";
                }
                case 23 -> {
                    need(o, 2);
                    if (o[1] < 2 || o[1] > 4) throw new ShaderCompilationException("Unsupported vector component count");
                    yield signature(o[0], depth + 1) + "x" + o[1];
                }
                case 24 -> {
                    need(o, 2);
                    if (o[1] < 2 || o[1] > 4) throw new ShaderCompilationException("Unsupported matrix column count");
                    yield "mat" + o[1] + "<" + signature(o[0], depth + 1) + ">";
                }
                case 28 -> {
                    need(o, 2);
                    Long count = constants.get(o[1]);
                    if (count == null || count < 1 || count > 4096) throw new ShaderCompilationException("Array length must be a bounded literal constant");
                    int stride = value(decorations.getOrDefault(id, Map.of()), ARRAY_STRIDE, "array stride");
                    yield signature(o[0], depth + 1) + "[" + count + ";stride=" + stride + "]";
                }
                default -> throw new ShaderCompilationException("Unsupported ABI type opcode " + type.opcode);
            };
        }

        private Type type(int id, int opcode) {
            Type result = types.get(id(id));
            if (result == null || result.opcode != opcode) throw new ShaderCompilationException("Unexpected SPIR-V type at ID " + id + ", expected opcode " + opcode);
            return result;
        }

        private int memberValue(int structure, int member, int decoration) {
            return value(memberDecorations.getOrDefault(new Member(structure, member), Map.of()), decoration, "member decoration " + decoration);
        }

        private int id(int id) {
            if (id <= 0 || id >= bound) throw new ShaderCompilationException("SPIR-V ID outside header bound");
            return id;
        }
    }

    private static int value(Map<Integer, int[]> decorations, int decoration, String label) {
        int[] values = decorations.get(decoration);
        if (values == null || values.length != 1) throw new ShaderCompilationException("Missing or invalid " + label);
        return values[0];
    }

    private static int stringEnd(int[] words, int first) {
        for (int i = first; i < words.length; i++) {
            int word = words[i];
            if ((word & 0xff) == 0 || (word & 0xff00) == 0 || (word & 0xff0000) == 0 || (word & 0xff000000) == 0) return i + 1;
        }
        throw new ShaderCompilationException("Unterminated SPIR-V string");
    }

    private static String literalString(int[] words, int first, int end) {
        ByteBuffer bytes = ByteBuffer.allocate((end - first) * 4).order(ByteOrder.LITTLE_ENDIAN);
        for (int i = first; i < end; i++) bytes.putInt(words[i]);
        int length = 0;
        while (length < bytes.capacity() && bytes.get(length) != 0) length++;
        return new String(bytes.array(), 0, length, StandardCharsets.UTF_8);
    }

    private static void need(int[] operands, int minimum) {
        if (operands.length < minimum) fail("malformed SPIR-V instruction operands");
    }

    private static void fail(String message) {
        throw new ShaderCompilationException(message);
    }
}
