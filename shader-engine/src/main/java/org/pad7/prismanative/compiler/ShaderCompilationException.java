package org.pad7.prismanative.compiler;

/** A candidate-program error; the active renderer must remain unchanged. */
public final class ShaderCompilationException extends IllegalArgumentException {
    public ShaderCompilationException(String message) {
        super(message);
    }

    public ShaderCompilationException(String message, Throwable cause) {
        super(message, cause);
    }
}
