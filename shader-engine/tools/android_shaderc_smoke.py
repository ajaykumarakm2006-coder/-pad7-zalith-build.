#!/usr/bin/env python3
"""Compile expanded native stages through an existing Android libshaderc C ABI.

This checks Android compiler output, not LWJGL JNI loading, Vulkan pipelines or
Minecraft rendering. It never creates a Vulkan instance or touches a game save.
"""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import time


class Compiler:
    def __init__(self, library):
        self.lib = ctypes.CDLL(str(library))
        signatures = {
            "shaderc_compiler_initialize": (ctypes.c_void_p, []),
            "shaderc_compiler_release": (None, [ctypes.c_void_p]),
            "shaderc_compile_options_initialize": (ctypes.c_void_p, []),
            "shaderc_compile_options_release": (None, [ctypes.c_void_p]),
            "shaderc_compile_options_set_target_env": (None, [ctypes.c_void_p, ctypes.c_int, ctypes.c_uint32]),
            "shaderc_compile_options_set_target_spirv": (None, [ctypes.c_void_p, ctypes.c_int]),
            "shaderc_compile_into_spv": (ctypes.c_void_p, [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t,
                                                          ctypes.c_int, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_void_p]),
            "shaderc_result_get_compilation_status": (ctypes.c_int, [ctypes.c_void_p]),
            "shaderc_result_get_error_message": (ctypes.c_char_p, [ctypes.c_void_p]),
            "shaderc_result_get_length": (ctypes.c_size_t, [ctypes.c_void_p]),
            "shaderc_result_get_bytes": (ctypes.c_void_p, [ctypes.c_void_p]),
            "shaderc_result_release": (None, [ctypes.c_void_p]),
        }
        for name, (result, arguments) in signatures.items():
            function = getattr(self.lib, name)
            function.restype, function.argtypes = result, arguments

    def compile(self, source, kind, name):
        lib = self.lib
        compiler = options = result = None
        try:
            compiler = lib.shaderc_compiler_initialize()
            options = lib.shaderc_compile_options_initialize()
            if not compiler or not options:
                raise RuntimeError("shaderc initialization failed")
            # shaderc_target_env_vulkan=0, shaderc_env_version_vulkan_1_2.
            lib.shaderc_compile_options_set_target_env(options, 0, (1 << 22) | (2 << 12))
            lib.shaderc_compile_options_set_target_spirv(options, 0x010500)
            encoded = source.encode("utf-8")
            result = lib.shaderc_compile_into_spv(compiler, encoded, len(encoded), kind,
                                                  name.encode("utf-8"), b"main", options)
            if not result:
                raise RuntimeError("shaderc returned no result")
            if lib.shaderc_result_get_compilation_status(result) != 0:
                raise ValueError(lib.shaderc_result_get_error_message(result).decode("utf-8", errors="replace"))
            length = lib.shaderc_result_get_length(result)
            if length < 20 or length > 8 * 1024 * 1024 or length % 4:
                raise RuntimeError("Invalid SPIR-V output length")
            owned = ctypes.string_at(lib.shaderc_result_get_bytes(result), length)
            if struct.unpack_from("<I", owned)[0] != 0x07230203:
                raise RuntimeError("Invalid SPIR-V magic")
            return owned
        finally:
            if result:
                lib.shaderc_result_release(result)
            if options:
                lib.shaderc_compile_options_release(options)
            if compiler:
                lib.shaderc_compiler_release(compiler)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--shaderc-library", type=Path, required=True)
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    compiler = Compiler(args.shaderc_library)
    cases = []
    sources = sorted(p for p in args.source_root.rglob("*") if p.is_file() and
                     (p.suffix in (".vsh", ".fsh", ".vert", ".frag")
                      or p.name.endswith((".vert.expanded.glsl", ".frag.expanded.glsl"))))
    if not sources:
        raise SystemExit("No expanded vertex/fragment sources found")
    for path in sources:
        started = time.monotonic_ns()
        relative = path.relative_to(args.source_root)
        vertex = path.suffix in (".vsh", ".vert") or path.name.endswith(".vert.expanded.glsl")
        bytecode = compiler.compile(path.read_text(), 0 if vertex else 1, str(relative))
        target = args.output / (str(relative) + ".spv")
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(bytecode)
        cases.append({"source": str(relative), "status": "pass", "spirvBytes": len(bytecode),
                      "sha256": hashlib.sha256(bytecode).hexdigest(),
                      "compileMilliseconds": (time.monotonic_ns() - started) / 1_000_000})
    for iteration in range(12):
        try:
            compiler.compile("#version 450\nthis is deliberately invalid", 1, "invalid.fsh")
            raise AssertionError("Invalid shader unexpectedly compiled")
        except ValueError:
            pass
    report = {"schema": 1, "kind": "Android shaderc C ABI smoke test",
              "librarySha256": hashlib.sha256(args.shaderc_library.read_bytes()).hexdigest(),
              "target": "Vulkan 1.2 / SPIR-V 1.5", "stages": cases, "intentionalErrorsRejected": 12,
              "lwjglJniTested": False, "vulkanPipelineTested": False, "minecraftRenderingTested": False}
    (args.output / "android-shaderc-report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
