#!/usr/bin/env python3
"""Native shaderc smoke test using Android ARM64 VulkanMod library.

Compiles the actual sample ZIP's vertex + fragment GLSL to SPIR-V and checks
that an intentionally invalid shader fails. This is NOT GPU pipeline testing.
"""
import argparse
import ctypes
from pathlib import Path
import re
import struct
import sys
from zipfile import ZipFile

def setup(lib_path):
    lib = ctypes.CDLL(str(lib_path))
    signatures = {
        'shaderc_compiler_initialize': (ctypes.c_void_p, []),
        'shaderc_compiler_release': (None, [ctypes.c_void_p]),
        'shaderc_compile_options_initialize': (ctypes.c_void_p, []),
        'shaderc_compile_options_release': (None, [ctypes.c_void_p]),
        'shaderc_compile_into_spv': (ctypes.c_void_p, [
            ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int,
            ctypes.c_char_p, ctypes.c_char_p, ctypes.c_void_p]),
        'shaderc_result_get_compilation_status': (ctypes.c_int, [ctypes.c_void_p]),
        'shaderc_result_get_error_message': (ctypes.c_char_p, [ctypes.c_void_p]),
        'shaderc_result_get_length': (ctypes.c_size_t, [ctypes.c_void_p]),
        'shaderc_result_get_bytes': (ctypes.c_void_p, [ctypes.c_void_p]),
        'shaderc_result_release': (None, [ctypes.c_void_p]),
    }
    for name, (ret, args) in signatures.items():
        fn = getattr(lib, name)
        fn.restype = ret
        fn.argtypes = args
    return lib

def inline_known_includes(source, includes):
    for _ in range(8):
        match = re.search(r'(?m)^[ \t]*#include[ \t]+"([^"]+)"[ \t]*$',source)
        if not match:
            return source
        name = match.group(1)
        if name not in ('light.glsl','fog.glsl'):
            raise ValueError(f"Unknown include: {name}")
        replacement = (includes / name).read_text()
        source = source[:match.start()] + replacement + source[match.end():]
    raise ValueError("Nested include depth exceeded")

def compile_stage(lib, compiler, options, src, kind, name, should_succeed=True):
    content = src.encode('utf-8')
    result = lib.shaderc_compile_into_spv(
        compiler, content, len(content), kind, name.encode(), b'main', options)
    if not result:
        raise RuntimeError('shaderc returned null result')
    try:
        status = lib.shaderc_result_get_compilation_status(result)
        error = lib.shaderc_result_get_error_message(result)
        error = error.decode('utf-8','replace') if error else ''
        if (status == 0) != should_succeed:
            raise AssertionError(f'{name} unexpected status {status}: {error[:900]}')
        if should_succeed:
            length = lib.shaderc_result_get_length(result)
            data = ctypes.string_at(lib.shaderc_result_get_bytes(result), length)
            assert len(data) >= 20 and struct.unpack('<I',data[:4])[0]==0x07230203
            print(f"PASS {name} compiled to SPIR-V ({length} bytes)")
        else:
            print(f"PASS invalid GLSL rejected (status={status})")
    finally:
        lib.shaderc_result_release(result)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--lib',required=True,type=Path)
    p.add_argument('--include-root',required=True,type=Path)
    p.add_argument('--pack-dir',type=Path,default=Path(__file__).resolve().parents[1]/'dist')
    args=p.parse_args()
    lib=setup(args.lib)
    compiler=lib.shaderc_compiler_initialize()
    opts=lib.shaderc_compile_options_initialize()
    if not compiler or not opts:
        raise RuntimeError('Failed to initialize native shaderc')
    try:
        for filename in ('PrismaNative-Natural-v0.3.zip','PrismaNative-WarmTorch-v0.3.zip'):
            with ZipFile(args.pack_dir/filename) as z:
                for suffix,kind in (('vsh',0),('fsh',1)):
                    src=z.read('shaders/basic/terrain/terrain.'+suffix).decode('utf-8')
                    src=inline_known_includes(src,args.include_root)
                    compile_stage(lib,compiler,opts,src,kind,filename+':'+suffix)
        compile_stage(lib,compiler,opts,'#version 450\nsyntax error !!\n',1,
                      'intentional-invalid-shader',False)
        print('PASS shaderc ARM64 native smoke (GLSL->SPIR-V + error path)')
    finally:
        lib.shaderc_compile_options_release(opts)
        lib.shaderc_compiler_release(compiler)

if __name__=='__main__':
    main()
