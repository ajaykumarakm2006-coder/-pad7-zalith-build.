package org.pad7.prismanative.compiler;

/** Backend-independent compilation boundary. Returned SPIR-V belongs to the caller. */
public interface ShaderCompiler {
    enum Stage { VERTEX, FRAGMENT }

    byte[] compile(String filename, String source, Stage stage);
}
