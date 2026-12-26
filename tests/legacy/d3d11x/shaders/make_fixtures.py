#!/usr/bin/env python3
"""Compiles the shaders of this folder with the compiler that comes with Windows and writes ../fixtures.inc, so that the tests run on every platform.

Run it on Windows after changing a shader: python make_fixtures.py"""
import ctypes, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
SHADERS = [("textured", "vs", "vs_5_0"), ("textured", "ps", "ps_5_0"), ("stress", "vs", "vs_5_0"), ("stress", "ps", "ps_5_0"), ("quad", "vs", "vs_5_0"), ("quad", "ps", "ps_5_0"), ("compute", "cs", "cs_5_0"), ("points", "gs", "gs_5_0"),
           ("multisampled", "cs", "cs_5_0")]


def compile_shader(source, entry, profile):
    dll = ctypes.WinDLL("d3dcompiler_47.dll")
    code, errors = ctypes.c_void_p(), ctypes.c_void_p()
    text = source.read_bytes()
    result = dll.D3DCompile(text, ctypes.c_size_t(len(text)), source.name.encode(), None, None, entry.encode(), profile.encode(), 0x8000, 0, ctypes.byref(code), ctypes.byref(errors))

    def blob(p):
        table = ctypes.cast(ctypes.cast(p, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
        data = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(table[3])(p)
        size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(table[4])(p)
        return ctypes.string_at(data, size)

    if result:
        sys.exit(f"{source.name}: {blob(errors).decode(errors='replace') if errors else hex(result & 0xffffffff)}")
    return blob(code)


lines = ["// Made by shaders/make_fixtures.py from the .hlsl files of that folder. Do not edit."]
for name, entry, profile in SHADERS:
    data = compile_shader(HERE / f"{name}.hlsl", entry, profile)
    lines.append(f"static const unsigned char k_{name}_{entry}[] = {{  // {len(data)} bytes")
    lines += ["    " + ",".join(str(b) for b in data[i:i + 48]) + "," for i in range(0, len(data), 48)]
    lines.append("};")
(HERE.parent / "fixtures.inc").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
print("fixtures.inc written")
