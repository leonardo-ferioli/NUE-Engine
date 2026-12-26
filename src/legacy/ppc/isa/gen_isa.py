"""Writes ops.inc (names, encodings and operands of every PowerPC instruction) from the instruction description of powerpc-rs and extra.yaml.

    python src/legacy/ppc/isa/gen_isa.py

The result is kept in the repository, so a build needs no Python. It needs PyYAML. Order: base, 64-bit, paired singles, AltiVec, VMX128, each as in the source.
"""
import pathlib

import yaml

HERE = pathlib.Path(__file__).resolve().parent
KEYWORDS = {"and", "or", "xor", "not"}
EXTENSIONS = {"Ppc64": "Ppc64", "PairedSingles": "Paired", "AltiVec": "Altivec", "Vmx128": "Vmx128"}
MODIFIERS = {"OE": ("kOe", 21), "Rc": ("kRc", 31), "LK": ("kLk", 31), "AA": ("kAa", 30), "RcAV": ("kRcAv", 21), "Rc128": ("kRc128", 25), "T": ("kT", 6)}
IGNORED = {"BP", "BNP", "BP_ND"}      # branch prediction: hints


def identifier(name):
    name = name.replace(".", "_rc")
    return name + "_" if name in KEYWORDS else name


def ranges(bits):
    """'16..21,11..16' or '30,16..21' -> [(16, 21), (11, 16)]; bit 0 is the most significant one."""
    out = []
    for part in str(bits).split(","):
        first, _, last = part.partition("..")
        out.append((int(first), int(last) if last else int(first) + 1))
    return out


def main():
    source = yaml.safe_load((HERE.parent / "third_party/powerpc-rs/isa.yaml").read_text(encoding="utf-8"))
    extra = yaml.safe_load((HERE / "extra.yaml").read_text(encoding="utf-8"))
    fields = {f["name"]: f for f in source["fields"]}
    groups = [("Base", source["opcodes"])]
    for key, ext in source["extensions"].items():
        for f in ext.get("fields", []):
            fields[f["name"]] = f
        groups.append((EXTENSIONS[key], ext["opcodes"]))
    for op in extra["opcodes"]:
        next(ops for name, ops in groups if name == EXTENSIONS[op["ext"]]).append(op)

    lines = ["// Written by gen_isa.py from third_party/powerpc-rs/isa.yaml (MIT OR Apache-2.0) and extra.yaml. Do not edit.",
             "// PPC_FIELD(identifier, name, kind, sign, shift, ranges...): bits [first, last) counted from the most significant one, joined from left to right"]
    used = []
    ops = []
    for ext, group in groups:
        for op in group:
            args = [a for a in op.get("args", []) if fields[a].get("bits") is not None]
            for a in args:
                if a not in used:
                    used.append(a)
            flags = []
            for m in op.get("modifiers", []):
                if m not in IGNORED:
                    flags.append(MODIFIERS[m][0])
            assert len(args) <= 6, op["name"]
            ops.append((ext, op, args, "|".join(flags) or "0"))
    for name in used:
        f = fields[name]
        parts = ", ".join(f"{{{a}, {b}}}" for a, b in ranges(f["bits"]))
        kind = {"GPR": "Gpr", "FPR": "Fpr", "VR": "Vr", "CRField": "CrField", "CRBit": "CrBit", "BranchDest": "Branch", "Offset": "Offset", "SPR": "Spr"}.get(f.get("arg"), "Number")
        lines.append(f'PPC_FIELD({name.replace(".", "_")}, "{name}", {kind}, {str(bool(f.get("signed"))).lower()}, {f.get("shift_left", 0)}, {parts})')
    lines.append("// PPC_OP(identifier, mnemonic, mask, pattern, extension, modifiers, operands...)")
    names = set()
    for ext, op, args, flags in ops:
        ident = identifier(op["name"])
        assert ident not in names, ident
        names.add(ident)
        operands = "".join(", " + a.replace(".", "_") for a in args)
        lines.append(f'PPC_OP({ident}, "{op["name"]}", 0x{op["bitmask"]:08x}, 0x{op["pattern"]:08x}, {ext}, {flags}{operands})')
    (HERE / "ops.inc").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(len(ops), "instructions,", len(used), "fields")


if __name__ == "__main__":
    main()
