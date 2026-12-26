# Writes include/nue_legacy/xbox/loader/kernel_exports.inc from nxdk's list of the kernel's exports (third_party/nxdk/xboxkrnl.exe.def, CC0-1.0): ordinal, name,
# convention and bytes of arguments, as the decorated names say: Name@8 stdcall, @Name@8 fastcall, Name cdecl, Name DATA.
#   python src/legacy/xbox/loader/tools/gen_exports.py
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[4]
lines = ["// Written by src/legacy/xbox/loader/tools/gen_exports.py from nxdk's xboxkrnl.exe.def (CC0-1.0). X(ordinal, name, kind, bytes of arguments)"]
exports = {}
for line in (HERE.parent / "third_party/nxdk/xboxkrnl.exe.def").read_text().splitlines():
    m = re.match(r"\s+(@?)(\w+?)(?:@(\d+))?\s+@\s*(\d+)\s+NONAME(\s+DATA)?\s*$", line)
    if m:
        fast, name, size, ordinal, data = m.groups()
        kind = "Data" if data else "Fastcall" if fast else "Stdcall" if size is not None else "Cdecl"
        exports[int(ordinal)] = f"X({ordinal}, {name}, {kind}, {size or 0})"
lines += [exports[n] for n in sorted(exports)]
(ROOT / "include/nue_legacy/xbox/loader/kernel_exports.inc").write_text("\n".join(lines) + "\n", newline="\n")
print(len(exports), "exports")
