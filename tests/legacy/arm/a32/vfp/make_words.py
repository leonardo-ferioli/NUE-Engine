# Writes words.inc, none.inc and cases.inc: instructions of VFPv2 with the texts that LLVM's disassembler gives them, in the spelling of NUE's format(), and words of the same
# space that are none. Not part of the build.
#
#   python -I make_words.py <llvm-objdump>
#
# Which words are asked for comes from the bit patterns of third_party/dynarmic, of every architecture; what they mean comes from LLVM alone, told that it has an ARMv6K with
# VFPv2. What NUE refuses although LLVM reads it is written down once more in refused(), apart from the decoder. Read with LLVM 23.1.
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
TABLE = HERE.parents[4] / "src/legacy/arm/third_party/dynarmic/a32_vfp.inc"
PLACE = 0x00100000                          # where test_a32_vfp_decode.cpp has each word


def elf(code):                              # a relocatable file with one section of code
    names, strings = b"\0.text\0.symtab\0.strtab\0.shstrtab\0", b"\0$a\0"
    symbols = struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0) + struct.pack("<IIIBBH", 1, 0, 0, 0, 0, 1)
    parts, at = [], 52
    for data in (code, symbols, strings, names):
        parts.append((at, len(data)))
        at += len(data) + (-len(data) % 4)
    body = b"".join(data + b"\0" * (-len(data) % 4) for data in (code, symbols, strings, names))
    header = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 1, 40, 1, 0, 0, at, 0x05000000, 52, 0, 0, 40, 5, 4)
    rows = [(0,) * 10, (1, 1, 6, 0, *parts[0], 0, 0, 4, 0), (7, 2, 0, 0, *parts[1], 3, 2, 4, 16), (15, 3, 0, 0, *parts[2], 0, 0, 1, 0), (23, 3, 0, 0, *parts[3], 0, 0, 1, 0)]
    return header + body + b"".join(struct.pack("<10I", *row) for row in rows)


def objdump(tool, words):
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "words.o"
        file.write_bytes(elf(b"".join(struct.pack("<I", w) for w in words)))
        out = subprocess.run([tool, "-d", "--no-show-raw-insn", "--triple=armv6k", "--mattr=+vfp2", str(file)], capture_output=True, text=True, check=True).stdout
    texts = {}
    for line in out.splitlines():
        found = re.match(r"\s*([0-9a-f]+):\s+(.*)", line)
        if found:
            texts[int(found[1], 16) // 4] = found[2]
    return [spelt(w, texts.get(n, "")) for n, w in enumerate(words)]


def spelt(word, text):                      # "-" for what is not VFP
    text = re.sub(r"\s*[@;].*", "", text).replace("\t", " ").strip().lower()
    name, _, rest = text.partition(" ")
    if not name.startswith(("v", "fldm", "fstm")):
        return "-"

    def listed(found):                      # {s0, s1, s2}: {s0-s2}
        names = found[1].split(", ")
        return "{%s}" % (names[0] if len(names) == 1 else names[0] + "-" + names[-1])

    rest = re.sub(r"\{([^}]*)\}", listed, rest)
    rest = re.sub(r"#(-?)(0x[0-9a-f]+|\d+)", lambda m: "#%s%s" % (m[1], "%d" % int(m[2], 0) if int(m[2], 0) < 10 else "0x%X" % int(m[2], 0)), rest)
    if name.startswith("vldr") and "[pc" in rest:                                               # where a literal is
        offset = int((re.search(r"#(-?(?:0x)?[0-9A-F]+)", rest) or [0, "0"])[1], 0)
        rest = re.sub(r"\[pc\]", "[pc]", rest) + " ; 0x%08X" % (PLACE + 8 + offset)
    return (name + " " + rest).strip()


def refused(word, text):                    # UNPREDICTABLE in ARM's manual, and what these processors have no register for
    name, _, rest = text.partition(" ")
    if any(int(n) > 15 for n in re.findall(r"\bd(\d+)", rest)):
        return True
    if name.startswith("vmov") and re.search(r"\bpc\b", rest) or re.fullmatch(r"vmsr\w* fpscr, pc", text):
        return True
    if name.startswith(("vmrs", "vmsr")) and "fpscr" not in rest:                               # the system's registers: VFP.md
        return True
    if name.startswith(("vmrs", "vmsr")) and word & 0xEF:                                       # bits that should be zero
        return True
    if name.startswith("vcvt") and "#" in rest:                                                 # fixed point came with VFPv3; LLVM reads it all the same
        return True
    pair = re.fullmatch(r"(\w+), (\w+), (?:d\d+|s\d+, s\d+)", rest)
    if name.startswith("vmov") and pair and pair[1] == pair[2]:
        return True
    if name.startswith(("vldm", "vstm", "fldm", "fstm")) and "pc!" in rest:
        return True
    if name.startswith(("vldm", "vstm", "vpush", "vpop", "fldm", "fstm")):                      # LLVM cuts a list that goes on after the last register
        count, first = (word & 0xFF) // (2 if word & 0x100 else 1), word >> 12 & 15 if word & 0x100 else (word >> 12 & 15) << 1 | word >> 22 & 1
        return count == 0 or first + count > (16 if word & 0x100 else 32) or bool(word & 0x100 and word >> 22 & 1)
    return False


def rows():
    for since, name, pattern in re.findall(r'INST\((\w+),\s*(\w+),\s*"[^"]*",\s*"([^"]+)"\)', TABLE.read_text()):
        if pattern.startswith("cccc"):
            yield since, name, pattern


def fill(pattern, choose):
    fields = {letter: choose(letter, pattern.count(letter)) for letter in dict.fromkeys(pattern) if letter not in "01-"}
    word, left = 0, {letter: pattern.count(letter) for letter in fields}
    for c in pattern:
        if c in fields:
            left[c] -= 1
            c = fields[c] >> left[c] & 1
        word = word << 1 | int(c)
    return word


def all_words():
    random.seed(11)
    found = []
    for _, name, pattern in rows():
        def anything(letter, bits):
            if letter == "c":
                return random.choice([14, 14, 14, 0, 1, 8, 10, 13])
            if letter in "DNM" and random.randrange(2):
                return 0
            if letter == "v" and bits == 8:
                return random.choice([1, 2, 3, 4, 5, 6, 7, 8, 15, 16, 32, 33, 0, 0xFF])
            return random.getrandbits(bits)

        found += [fill(pattern, anything) for _ in range(24)]
        for wide in (0, 1):                 # an example of each size and its neighbours: one of the fixed bits is another one
            example = fill(pattern, lambda letter, bits: {"c": 14, "z": wide, "n": 1, "d": 4, "m": 2, "t": 3, "u": 5, "U": 1, "u": 5, "p": 0, "w": 1, "v": 4}.get(letter, 0))
            found += [example] + [example ^ 1 << 31 - place for place in range(4, 32) if pattern[place] in "01"]
    found += [0xE0000000 | 6 << 25 | mode << 20 | rn << 16 | 2 << 12 | 10 << 8 | wide << 8 | n for mode in range(32) for rn in (1, 13, 15) for wide in (0, 1) for n in (2, 3, 40)]
    found = [w for w in found if w >> 28 != 15 and w >> 25 & 7 >= 6 and w >> 24 & 15 != 15 and w >> 9 & 7 == 5]
    return list(dict.fromkeys(found))


# What the guest is made of: every operation in both sizes, in and out of the first bank, and every way between the registers.
def case_words():
    found = []
    single = lambda base, d, n, m: base | (d & 1) << 22 | (d >> 1) << 12 | (n & 1) << 7 | (n >> 1) << 16 | (m & 1) << 5 | m >> 1
    double = lambda base, d, n, m: base | 0x100 | d << 12 | n << 16 | m
    for base in (0xEE000A00, 0xEE000A40, 0xEE100A00, 0xEE100A40, 0xEE200A00, 0xEE200A40, 0xEE300A00, 0xEE300A40, 0xEE800A00):
        found += [single(base, 0, 1, 2), single(base, 9, 17, 26), single(base, 12, 21, 3), single(base, 24, 24, 24), double(base, 0, 1, 2), double(base, 5, 9, 14), double(base, 4, 8, 3)]
    for base in (0xEEB00A40, 0xEEB00AC0, 0xEEB10A40, 0xEEB10AC0):
        found += [single(base, 0, 0, 2), single(base, 11, 0, 25), single(base, 16, 0, 5), double(base, 0, 0, 2), double(base, 6, 0, 13), double(base, 9, 0, 1)]
    for base in (0xEEB40A40, 0xEEB40AC0):
        found += [single(base, 1, 0, 2), single(base, 20, 0, 9), double(base, 1, 0, 2), double(base, 10, 0, 3)]
    for base in (0xEEB50A40, 0xEEB50AC0):
        found += [single(base, 1, 0, 0), single(base, 20, 0, 0), double(base, 1, 0, 0), double(base, 10, 0, 0)]
    found += [0xEEB70AE0, 0xEEB7CAE4, 0xEEB70BC1, 0xEEF7ABCC]                                   # vcvt between the sizes
    for base in (0xEEB80A40, 0xEEB80AC0, 0xEEBC0A40, 0xEEBC0AC0, 0xEEBD0A40, 0xEEBD0AC0):       # from and to integers
        found += [single(base, 0, 0, 1), single(base, 19, 0, 28)]
        found += [base | 0x100 | 0x20 | 2, base | 0x100 | 9 << 12 | 11] if base < 0xEEBC0000 else [base | 0x100 | 2, base | 0x100 | 1 << 22 | 9 << 12 | 11]
    found += [0xEE101A10, 0xEE192A90, 0xEE001A10, 0xEE092A90, 0xEE101B10, 0xEE001B10, 0xEE192B10, 0xEE092B10]
    found += [0xEC510B12, 0xEC43CB1F, 0xEC510A11, 0xEC432A3E, 0xEC432A1E]
    found += [0xEEE12A10, 0xEEF13A10, 0xEEF1FA10]
    found += [0x0E300A81, 0x1E300A81, 0xCEB00A60, 0xBE388B0A]                                   # with a condition
    return list(dict.fromkeys(found))


def lines(tool, words):
    for word, text in zip(words, objdump(tool, words)):
        yield word, "-" if text != "-" and refused(word, text) else text


def write(name, head, rows):
    with open(HERE / name, "w", newline="\n") as file:
        file.write("// Made by make_words.py, which says what it is.\n// " + head + "\n")
        file.writelines(rows)


def main():
    tool = sys.argv[1]
    words = list(lines(tool, all_words()))
    write("words.inc", "word, its text on the ARM11", ['{0x%08Xu, "%s"},\n' % row for row in words if row[1] != "-"])
    none = ["0x%08Xu," % word for word, text in words if text == "-"]
    write("none.inc", "words that are nothing on the ARM11, or that NUE refuses", [" ".join(none[n:n + 12]) + "\n" for n in range(0, len(none), 12)])
    cases = list(lines(tool, case_words()))
    assert all(text != "-" for _, text in cases), [("%08X" % word) for word, text in cases if text == "-"]
    write("cases.inc", "word, its text", ['{0x%08Xu, "%s"},\n' % row for row in cases])


main()
