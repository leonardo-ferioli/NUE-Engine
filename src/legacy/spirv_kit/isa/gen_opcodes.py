"""Writes opcodes.inc (number, name, operands and capability of every instruction a shader may have) and names.inc (names of the numbers in their operands) from the
grammar of SPIRV-Headers.

    python src/legacy/spirv_kit/isa/gen_opcodes.py <folder with spirv.core.grammar.json and extinst.glsl.std.450.grammar.json>

The result is kept in the repository, so a build needs neither Python nor the grammar. The letters of the operands are explained in opcodes.hpp.
"""
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
LETTERS = {
    "IdResultType": "T", "IdResult": "R", "IdRef": "i", "IdScope": "i", "IdMemorySemantics": "i", "LiteralInteger": "n", "FPEncoding": "n", "LiteralString": "s",
    "LiteralContextDependentNumber": "c", "LiteralExtInstInteger": "x", "LiteralSpecConstantOpInteger": "q", "Capability": "C", "ExecutionModel": "E", "ExecutionMode": "X",
    "StorageClass": "S", "Decoration": "D", "MemoryAccess": "A", "ImageOperands": "M", "FunctionControl": "F", "LoopControl": "L", "SelectionControl": "l", "Dim": "d",
    "ImageFormat": "f", "AddressingModel": "m", "MemoryModel": "o", "AccessQualifier": "n", "SourceLanguage": "g", "GroupOperation": "n",
    "PairLiteralIntegerIdRef": "w", "PairIdRefLiteralInteger": "W", "PairIdRefIdRef": "p",
}
NOT_IN_SHADERS = {"Kernel", "Pipes", "PipeStorage", "DeviceEnqueue", "Groups", "NamedBarrier", "SubgroupDispatch", "GenericPointer", "Addresses", "LiteralSampler"}
MORE = {4416, 5380, 5381}                                    # OpTerminateInvocation, OpDemoteToHelperInvocation, OpIsHelperInvocationEXT
NAMES = {"C": ("Capability", 72, {4427, 5254, 5379}), "E": ("ExecutionModel", 6, set()), "X": ("ExecutionMode", 40, set()), "S": ("StorageClass", 13, set()),
         "D": ("Decoration", 48, set()), "b": ("BuiltIn", 44, {4424, 4425, 4426}), "d": ("Dim", 7, set()), "f": ("ImageFormat", 42, set()),
         "m": ("AddressingModel", 3, set()), "o": ("MemoryModel", 4, set()), "g": ("SourceLanguage", 13, set()), "M": ("ImageOperands", 1 << 17, set()),
         "A": ("MemoryAccess", 64, set()), "F": ("FunctionControl", 16, set()), "L": ("LoopControl", 512, set()), "l": ("SelectionControl", 4, set())}


def number(value):
    return int(value, 0) if isinstance(value, str) else value


def fill(items):
    """As many as fit in a line of 165 characters."""
    lines, line = [], ""
    for item in items:
        if line and len(line) + 1 + len(item) > 165:
            lines.append(line)
            line = ""
        line += (" " if line else "") + item
    return "\n".join(lines + [line]) + "\n"


def main():
    source = pathlib.Path(sys.argv[1])
    grammar = json.loads((source / "spirv.core.grammar.json").read_text(encoding="utf-8"))
    glsl = json.loads((source / "extinst.glsl.std.450.grammar.json").read_text(encoding="utf-8"))
    kinds = {k["kind"]: k for k in grammar["operand_kinds"]}
    capabilities = {e["enumerant"]: number(e["value"]) for e in kinds["Capability"]["enumerants"]}

    ops, seen = [], set()
    for i in grammar["instructions"]:
        code, needs = i["opcode"], i.get("capabilities", [])
        if (code > 400 and code not in MORE) or code in seen or (needs and all(c in NOT_IN_SHADERS for c in needs)):
            continue
        seen.add(code)
        shape = "".join(LETTERS[o["kind"]] + o.get("quantifier", "") for o in i.get("operands", []))
        needs = [c for c in needs if c not in NOT_IN_SHADERS]
        capability = 0 if not needs or "Shader" in needs or "Matrix" in needs else capabilities[needs[0]]    # every shader has these two
        ops.append(f'OP({code}, "{i["opname"]}", "{shape}", {capability})')
    head = "// Written by gen_opcodes.py from the grammar of SPIRV-Headers (../LICENSE-SPIRV-Headers.md). Do not edit.\n"
    (HERE / "opcodes.inc").write_text(head + fill(ops), encoding="utf-8", newline="\n")

    names = []
    for letter, (kind, below, more) in NAMES.items():
        done = set()
        for e in kinds[kind]["enumerants"]:
            value = number(e["value"])
            if (value < below or value in more) and value not in done:
                done.add(value)
                names.append(f"NAME('{letter}', {value}, \"{e['enumerant']}\")")
    names += [f"NAME('x', {i['opcode']}, \"{i['opname']}\")" for i in glsl["instructions"]]
    (HERE / "names.inc").write_text(head + fill(names), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
