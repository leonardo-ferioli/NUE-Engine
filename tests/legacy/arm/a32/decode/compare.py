# Holds reference.py against the disassemblers of LLVM and, when Python has it, Capstone, and lists what they say differently. Not a test of the build: it is how the texts were
# reviewed, and how to review them again after a change.
#
#   python -I compare.py <llvm-objdump>
#
# Both know later architectures and read what the manual leaves open; README.md of src/legacy/arm/a32/decode says which of the differences are meant.
import collections
import importlib.util
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("reference", HERE / "reference.py")
reference = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reference)


def elf(code, thumb):                       # a relocatable file with one section of code
    names = b"\0.text\0.symtab\0.strtab\0.shstrtab\0"
    strings = b"\0$t\0" if thumb else b"\0$a\0"
    symbols = struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0) + struct.pack("<IIIBBH", 1, 0, 0, 0, 0, 1)
    parts, at = [], 52
    for data in (code, symbols, strings, names):
        parts.append((at, len(data)))
        at += len(data) + (-len(data) % 4)
    body = b"".join(data + b"\0" * (-len(data) % 4) for data in (code, symbols, strings, names))
    header = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 1, 40, 1, 0, 0, at, 0x05000000, 52, 0, 0, 40, 5, 4)
    rows = [(0, 0, 0, 0, 0, 0, 0, 0, 0, 0), (1, 1, 6, 0, *parts[0], 0, 0, 4, 0), (7, 2, 0, 0, *parts[1], 3, 2, 4, 16), (15, 3, 0, 0, *parts[2], 0, 0, 1, 0), (23, 3, 0, 0, *parts[3], 0, 0, 1, 0)]
    return header + body + b"".join(struct.pack("<10I", *row) for row in rows)


def objdump(tool, code, thumb, triple):
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "words.o"
        file.write_bytes(elf(code, thumb))
        out = subprocess.run([tool, "-d", "--no-show-raw-insn", "--triple=" + triple, str(file)], capture_output=True, text=True, check=True).stdout
    texts = {}
    for line in out.splitlines():
        found = re.match(r"\s*([0-9a-f]+):\s+(.*)", line)
        if found:
            texts[int(found[1], 16)] = found[2]
    return texts


def plain(text, at):                        # one spelling for all: every register and number by itself, names in one syntax. Relative addresses go
    if text == "-" or "unknown" in text:
        return "-"
    t = re.sub(r"\s*[@;].*|\s*<.*", "", text).lower().replace("\t", " ").strip()
    t = re.sub(r"\br(\d+)-r(\d+)\b", lambda m: ", ".join("r%d" % n for n in range(int(m[1]), int(m[2]) + 1)), t)
    t = re.sub(r"\b(sb|sl|fp|ip)\b", lambda m: {"sb": "r9", "sl": "r10", "fp": "r11", "ip": "r12"}[m[1]], t)
    t = re.sub(r"#?-?0x[0-9a-f]+", lambda m: ("#-" if "-" in m[0] else "#") + str(int(m[0].lstrip("#-"), 16)), t)
    t = re.sub(r"#-(\d{6,})$", lambda m: "#" + str(2 ** 32 - int(m[1])), t)                                # an operand of 32 bits with its sign
    t = re.sub(r"#(\d+), #(\d+)$", lambda m: "#" + str((int(m[1]) >> int(m[2]) | int(m[1]) << (32 - int(m[2]))) & 0xFFFFFFFF), t)     # and as a byte and a rotation
    t = re.sub(r"^(msr\S* )apsr_(nzcvqg|nzcvq|g)\b", lambda m: m[1] + "cpsr_" + {"nzcvqg": "fs", "nzcvq": "f", "g": "s"}[m[2]], t)
    t = t.replace("} ^", "}^").replace("apsr_nzcv", "FLAGS").replace("apsr", "cpsr")
    t = re.sub(r"\b(cpsr|spsr)_([fsxc]+)", lambda m: m[1] + "_" + "".join(sorted(m[2])), t)
    name, _, rest = t.partition(" ")
    name = name.replace(".w", "").replace(".n", "")
    name = re.sub(r"^(\w+?)hs$", r"\1cs", re.sub(r"^(?!umlal|smlal|mul|smul)(\w+?)lo$", r"\1cc", name))
    name = {"swi": "svc", "ldmia": "ldm", "stmia": "stm"}.get(name, name)
    rest = re.sub(r"\s+", " ", rest.strip())
    rest = re.sub(r"\[(\w+), #-?0\]$", r"[\1]", rest)
    rest = re.sub(r"\{(\d+)\}$", r"{#\1}", rest)
    if name[:2] in ("cd", "mr", "mc"):
        rest = rest.replace("#", "")
    # pop and push of one register, which are transfers of a word in ARM state
    one = re.fullmatch(r"\{(\w+)\}", rest)
    if one and name[:3] == "pop" and at is not None:
        name, rest = "ldr" + name[3:], one[1] + ", [sp], #4"
    if one and name[:4] == "push" and at is not None:
        name, rest = "str" + name[4:], one[1] + ", [sp, #-4]!"
    return (name + " " + rest).strip()


def relative(text, at, width):              # a branch of ours, which names an address, as llvm-objdump writes it: the address counted from the start of its section
    return re.sub(r"^((?:b|bl|blx)(?:%s)?) (0x[0-9a-f]+)$" % "|".join(c for c in reference.CONDITIONS if c), lambda m: "%s #%d" % (m[1], int(m[2], 16)), text, flags=re.I)


def stem(text):                             # the instruction's name without its condition and s
    name = text.split(" ")[0]
    for op in sorted("and eor sub rsb add adc sbc rsc tst teq cmp cmn orr mov bic mvn lsl lsr asr ror rrx mul mla umull umlal smull smlal swp swpb ldr ldrb ldrt ldrbt ldrsb ldrh ldrsh "
                     "ldrd str strb strt strbt strh strd ldm ldmda ldmdb ldmib stm stmda stmdb stmib push pop b bl bx blx svc bkpt mrs msr mrc mcr mrrc mcrr cdp ldc ldcl stc stcl nop clz "
                     "qadd qsub qdadd qdsub pld".split(), key=len, reverse=True):
        if re.fullmatch(op + "s?(%s|hs|lo)?" % "|".join(c for c in reference.CONDITIONS if c), name):
            return op
    return name


def report(title, pairs):
    kinds = collections.defaultdict(list)
    same = 0
    for key, ours, theirs in pairs:
        if ours == theirs:
            same += 1
            continue
        kind = "only we refuse" if ours == "-" else "only they refuse" if theirs == "-" else "other text"
        kinds[kind, stem(theirs if ours == "-" else ours)].append("%s  %-44s %s" % (key, ours, theirs))
    print("%s: %d the same, %d not" % (title, same, sum(len(v) for v in kinds.values())))
    for group, lines in sorted(kinds.items()):
        print("  %s, %s: %d\n    %s" % (*group, len(lines), "\n    ".join(lines[:: max(1, len(lines) // 6)][:6])))


def words():
    chosen = reference.word_list()
    for high in range(256):
        chosen += reference.space_words(high)
    return list(dict.fromkeys(chosen))


def main():
    tool = sys.argv[1]
    arm = words()
    for arch, triple in ((reference.V4T, "armv6"), (reference.V5TE, "armv6")):       # below armv6 it refuses every multiplication
        theirs = objdump(tool, b"".join(struct.pack("<I", w) for w in arm), False, triple)
        pairs = []
        for k, w in enumerate(arm):
            ours = reference.arm(w, 4 * k, arch)
            pairs.append(("%08X" % w, plain(relative(ours, 4 * k, 4), 0), plain(theirs.get(4 * k, "-"), 0)))
        report("ARM words, arch %d, %s" % (arch, triple), pairs)
    # Each halfword alone, with a nop behind it; the first halves of bl with each kind of second half
    code, keys = b"", []
    for h in range(0x10000):
        for second in reference.SECONDS if h >> 11 == 30 else (0x46C0,):
            keys.append((len(code), h, second))
            code += struct.pack("<HHHH", h, second, 0x46C0, 0x46C0)
    for arch, triple in ((reference.V4T, "thumbv6"), (reference.V5TE, "thumbv6")):
        theirs = objdump(tool, code, True, triple)
        pairs = []
        for at, h, second in keys:
            ours = reference.thumb(h, second, at, arch)
            pairs.append(("%04X %04X" % (h, second), plain(relative(ours, at, 2), None), plain(theirs.get(at, "-"), None)))
        report("Thumb, arch %d, %s" % (arch, triple), pairs)
    try:
        import capstone
    except ImportError:
        print("no Capstone here")
        return
    engine = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
    pairs = []
    for w in arm:
        found = [i for i in engine.disasm(struct.pack("<I", w), reference.ARM_AT, 1)]
        pairs.append(("%08X" % w, plain(relative(reference.arm(w, reference.ARM_AT, reference.V5TE), 0, 4), 0), plain(found[0].mnemonic + " " + found[0].op_str if found else "-", 0)))
    report("ARM words, Capstone " + capstone.__version__, pairs)
    engine = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
    pairs = []
    for at, h, second in keys:
        found = [i for i in engine.disasm(struct.pack("<HH", h, second), reference.THUMB_AT, 1)]
        pairs.append(("%04X %04X" % (h, second), plain(relative(reference.thumb(h, second, reference.THUMB_AT, reference.V5TE), 0, 2), None),
                      plain(found[0].mnemonic + " " + found[0].op_str if found else "-", None)))
    report("Thumb, Capstone " + capstone.__version__, pairs)


if __name__ == "__main__":
    main()
