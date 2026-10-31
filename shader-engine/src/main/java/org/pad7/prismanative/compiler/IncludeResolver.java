package org.pad7.prismanative.compiler;

import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.Deque;
import java.util.HashMap;
import java.util.Map;
import java.util.Set;
import java.util.function.Function;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Confined literal-include expansion for native packs, before GLSL preprocessing.
 * Conditional includes are expanded too; include guards do not legalize cycles.
 * This deliberately small dialect does not claim PC-pack preprocessing semantics.
 */
public final class IncludeResolver {
    private static final int MAX_DEPTH = 32;
    private static final int MAX_INCLUDES = 256;
    private static final int MAX_EXPANDED_BYTES = 2 * 1024 * 1024;
    private static final Set<String> BACKEND_INCLUDES = Set.of("light.glsl", "fog.glsl");
    private static final Pattern INCLUDE = Pattern.compile("^\\s*#\\s*include\\s*[\"<]([^\">]+)[\">]\\s*(?://.*)?$");
    private static final Pattern INCLUDE_DIRECTIVE = Pattern.compile("^\\s*#\\s*include\\b.*$");
    private static final Pattern VERSION = Pattern.compile("^\\s*#\\s*version\\s+([0-9]+)(?:\\s+(?:core|compatibility))?\\s*(?://.*)?$");

    private IncludeResolver() {}

    public static String expand(String path, String source, Map<String, String> packIncludes,
                                Function<String, String> backendInclude) {
        if (path == null || source == null || packIncludes == null || backendInclude == null) {
            throw new IllegalArgumentException("Include resolver arguments must not be null");
        }
        String normalized = normalize(path);
        validateVersion(source, normalized);
        Context context = new Context(packIncludes, backendInclude);
        String result = context.expand(normalized, source, true);
        if (result.getBytes(StandardCharsets.UTF_8).length > MAX_EXPANDED_BYTES) {
            throw new ShaderCompilationException(normalized + ": expanded shader exceeds 2 MiB");
        }
        return result;
    }

    private static void validateVersion(String source, String path) {
        boolean inBlockComment = false;
        for (String line : source.split("\\R", -1)) {
            StringBuilder visible = new StringBuilder();
            for (int i = 0; i < line.length(); i++) {
                if (inBlockComment) {
                    if (i + 1 < line.length() && line.charAt(i) == '*' && line.charAt(i + 1) == '/') {
                        inBlockComment = false;
                        i++;
                    }
                } else if (i + 1 < line.length() && line.charAt(i) == '/' && line.charAt(i + 1) == '*') {
                    inBlockComment = true;
                    i++;
                } else if (i + 1 < line.length() && line.charAt(i) == '/' && line.charAt(i + 1) == '/') {
                    break;
                } else visible.append(line.charAt(i));
            }
            if (visible.toString().isBlank()) continue;
            Matcher version = VERSION.matcher(visible);
            if (!version.matches()) throw new ShaderCompilationException(path + ": #version must be the first non-comment directive");
            int number;
            try { number = Integer.parseInt(version.group(1)); }
            catch (NumberFormatException e) { throw new ShaderCompilationException(path + ": invalid GLSL version", e); }
            if (number != 450 && number != 460) {
                throw new ShaderCompilationException(path + ": native Vulkan GLSL requires #version 450 or 460");
            }
            return;
        }
        throw new ShaderCompilationException(path + ": missing #version");
    }

    private static String normalize(String value) {
        if (value.isEmpty() || value.indexOf('\\') >= 0 || value.indexOf('\0') >= 0 || value.indexOf(':') >= 0) {
            throw new ShaderCompilationException("Invalid virtual shader path: " + value);
        }
        String path = value.startsWith("/") ? value.substring(1) : value;
        Deque<String> parts = new ArrayDeque<>();
        for (String part : path.split("/", -1)) {
            if (part.equals("..")) {
                if (parts.size() <= 1) throw new ShaderCompilationException("Include escapes shader root: " + value);
                parts.removeLast();
            } else if (!part.equals(".") && !part.isEmpty()) parts.addLast(part);
        }
        String result = String.join("/", parts);
        if (!result.startsWith("shaders/")) throw new ShaderCompilationException("Include escapes shaders/: " + value);
        return result;
    }

    private static final class Context {
        private final Map<String, String> includes;
        private final Function<String, String> backend;
        private final Deque<String> stack = new ArrayDeque<>();
        private final Map<String, Integer> sourceIds = new HashMap<>();
        private int includeCount;
        private long emittedCharacters;

        private Context(Map<String, String> includes, Function<String, String> backend) {
            this.includes = includes;
            this.backend = backend;
        }

        private String expand(String path, String source, boolean root) {
            if (stack.size() >= MAX_DEPTH) throw new ShaderCompilationException(path + ": include depth exceeds " + MAX_DEPTH);
            if (stack.contains(path)) throw new ShaderCompilationException(path + ": include cycle " + String.join(" -> ", stack));
            if (!root && ++includeCount > MAX_INCLUDES) throw new ShaderCompilationException(path + ": too many includes");
            int sourceId = sourceIds.computeIfAbsent(path, ignored -> sourceIds.size() + 1);
            stack.addLast(path);
            StringBuilder result = new StringBuilder();
            String[] lines = source.split("\\R", -1);
            boolean inBlockComment = false;
            try {
                for (int i = 0; i < lines.length; i++) {
                    String line = lines[i];
                    CommentLine parsedLine = withoutComments(line, inBlockComment);
                    inBlockComment = parsedLine.inBlockComment;
                    String directive = parsedLine.visible;
                    Matcher include = INCLUDE.matcher(directive);
                    if (include.matches()) {
                        String requested = include.group(1);
                        String candidate = normalize(requested.startsWith("/") ? "shaders/" + requested.substring(1)
                                : path.substring(0, path.lastIndexOf('/') + 1) + requested);
                        String content = includes.get(candidate);
                        if (content == null && BACKEND_INCLUDES.contains(requested)) {
                            candidate = "shaders/backend/" + requested;
                            content = backend.apply(requested);
                        }
                        if (content == null) throw new ShaderCompilationException(path + ":" + (i + 1) + ": missing include " + requested);
                        int childId = sourceIds.computeIfAbsent(candidate, ignored -> sourceIds.size() + 1);
                        append(result, "// PrismaNative source " + childId + ": " + candidate + "\n#line 1 " + childId + "\n");
                        append(result, expand(candidate, content, false));
                        append(result, "\n#line " + (i + 2) + " " + sourceId + "\n");
                    } else {
                        if (INCLUDE_DIRECTIVE.matcher(directive).matches()) {
                            throw new ShaderCompilationException(path + ":" + (i + 1) + ": only literal #include paths are supported");
                        }
                        if (!root && directive.matches("\\s*#\\s*version\\b.*")) {
                            throw new ShaderCompilationException(path + ": #version is forbidden inside includes");
                        }
                        append(result, line + "\n");
                    }
                }
            } finally {
                stack.removeLast();
            }
            return result.toString();
        }

        private void append(StringBuilder result, String value) {
            // Count copied expansion work as well as final characters. This also
            // bounds intentionally explosive repeated include expansion.
            emittedCharacters += value.length();
            if (emittedCharacters > MAX_EXPANDED_BYTES) throw new ShaderCompilationException("Expanded include budget exceeds 2 MiB");
            result.append(value);
        }
    }

    private record CommentLine(String visible, boolean inBlockComment) {}

    private static CommentLine withoutComments(String line, boolean inBlockComment) {
        StringBuilder visible = new StringBuilder();
        boolean quoted = false;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (inBlockComment) {
                if (i + 1 < line.length() && c == '*' && line.charAt(i + 1) == '/') {
                    inBlockComment = false;
                    visible.append(' ');
                    i++;
                }
            } else if (!quoted && i + 1 < line.length() && c == '/' && line.charAt(i + 1) == '*') {
                inBlockComment = true;
                i++;
            } else if (!quoted && i + 1 < line.length() && c == '/' && line.charAt(i + 1) == '/') {
                break;
            } else {
                visible.append(c);
                if (c == '"') quoted = !quoted;
            }
        }
        return new CommentLine(visible.toString(), inBlockComment);
    }
}
