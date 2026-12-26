"""Writes shaders.h from shaders.glsl. Needs glslc: --glslc, or ANDROID_NDK_HOME (shader-tools), or on the PATH. The header is committed, so building the tests needs neither."""
import argparse, glob, os, re, shutil, struct, subprocess, tempfile

here = os.path.dirname(os.path.abspath(__file__))
parser = argparse.ArgumentParser()
parser.add_argument("--glslc")
args = parser.parse_args()
ndk = os.environ.get("ANDROID_NDK_HOME", "")
glslc = args.glslc or shutil.which("glslc") or next(iter(glob.glob(os.path.join(ndk, "shader-tools", "*", "glslc*"))), None)
if not glslc:
    raise SystemExit("glslc not found")

parts = re.split(r"^//@ (\w+)\.(\w+)\n", open(os.path.join(here, "shaders.glsl"), encoding="utf-8").read(), flags=re.M)[1:]
out = ["// Made by make_shaders.py from shaders.glsl. Do not edit.", "#pragma once", "#include <cstdint>", ""]
with tempfile.TemporaryDirectory() as tmp:
    for name, stage, text in zip(parts[0::3], parts[1::3], parts[2::3]):
        source, binary = os.path.join(tmp, f"{name}.{stage}"), os.path.join(tmp, "out.spv")
        with open(source, "w", encoding="utf-8") as f:
            f.write(text.replace("#version 450\n", "#version 450\n#extension GL_EXT_samplerless_texture_functions : enable\n"))
        subprocess.run([glslc, "--target-env=vulkan1.1", "-O", "-o", binary, source], check=True)
        data = open(binary, "rb").read()
        words = struct.unpack(f"<{len(data) // 4}I", data)
        out.append(f"static const uint32_t {name}_{stage}[] = {{")
        out += ["    " + " ".join(f"0x{w:x}," for w in words[i:i + 20]) for i in range(0, len(words), 20)]
        out.append("};")
with open(os.path.join(here, "shaders.h"), "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(out) + "\n")
print(f"{len(parts) // 3} shaders")
