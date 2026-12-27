# Writes words.inc, none.inc and cases.inc: instructions of the ARMv6 with the texts that LLVM's disassembler gives them, in the spelling of NUE's format(), and words that
# are none. Not part of the build.
#
#   python -I make_words.py <llvm-objdump>
#
# Which words are asked for comes from the bit patterns of third_party/dynarmic; what they mean comes from LLVM alone, and which of them are refused although LLVM reads
# them is written down once more in refused(), apart from the decoder. Read with LLVM 23.1.
import pathlib
import random
import re
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
TABLE = HERE.parents[4] / "src/legacy/arm/third_party/dynarmic/a32_arm.inc"
CONDITIONS = "eq ne cs cc mi pl vs vc hi ls ge lt gt le".split()
NAMES = ("sxtb sxtb16 sxth sxtab sxtab16 sxtah uxtb uxtb16 uxth uxtab uxtab16 uxtah rev rev16 revsh pkhbt pkhtb ssat ssat16 usat usat16 sel usad8 usada8 smlad smladx smlsd smlsdx "
         "smuad smuadx smusd smusdx smlald smlaldx smlsld smlsldx smmul smmulr smmla smmlar smmls smmlsr umaal ldrex ldrexb ldrexh ldrexd strex strexb strexh strexd clrex cps cpsie cpsid "
         "setend srsda srsia srsdb srsib rfeda rfeia rfedb rfeib yield wfe wfi sev").split()
PARALLEL = [kind + what for kind in ("s", "q", "sh", "u", "uq", "uh") for what in ("add16", "asx", "sax", "sub16", "add8", "sub8")]
NAMES += PARALLEL
WITH_CONDITION = {name + c: name for name in NAMES for c in [""] + CONDITIONS}
MODES = (0x10, 0x11, 0x12, 0x13, 0x17, 0x1B, 0x1F)


def elf(code, thumb):                       # a relocatable file with one section of code
    names, strings = b"\0.text\0.symtab\0.strtab\0.shstrtab\0", b"\0$t\0" if thumb else b"\0$a\0"
    symbols = struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0) + struct.pack("<IIIBBH", 1, 0, 0, 0, 0, 1)
    parts, at = [], 52
    for data in (code, symbols, strings, names):
        parts.append((at, len(data)))
        at += len(data) + (-len(data) % 4)
    body = b"".join(data + b"\0" * (-len(data) % 4) for data in (code, symbols, strings, names))
    header = b"\x7fELF\x01\x01\x01" + b"\0" * 9 + struct.pack("<HHIIIIIHHHHHH", 1, 40, 1, 0, 0, at, 0x05000000, 52, 0, 0, 40, 5, 4)
    rows = [(0,) * 10, (1, 1, 6, 0, *parts[0], 0, 0, 4, 0), (7, 2, 0, 0, *parts[1], 3, 2, 4, 16), (15, 3, 0, 0, *parts[2], 0, 0, 1, 0), (23, 3, 0, 0, *parts[3], 0, 0, 1, 0)]
    return header + body + b"".join(struct.pack("<10I", *row) for row in rows)


def objdump(tool, words, thumb):
    code = b"".join(struct.pack("<H" if thumb else "<I", w) for w in words)
    with tempfile.TemporaryDirectory() as folder:
        file = pathlib.Path(folder) / "words.o"
        file.write_bytes(elf(code, thumb))
        out = subprocess.run([tool, "-d", "--no-show-raw-insn", "--triple=" + ("thumbv6k" if thumb else "armv6k"), str(file)], capture_output=True, text=True, check=True).stdout
    texts = {}
    for line in out.splitlines():
        found = re.match(r"\s*([0-9a-f]+):\s+(.*)", line)
        if found:
            texts[int(found[1], 16) // (2 if thumb else 4)] = found[2]
    return [spelt(texts.get(n, "")) for n in range(len(words))]


def spelt(text):                            # "-" for what is not one of NAMES
    text = re.sub(r"\s*[@;].*", "", text).replace("\t", " ").strip()
    name, _, rest = text.partition(" ")
    if name not in WITH_CONDITION:
        return "-"
    hexadecimal = WITH_CONDITION[name].startswith(("cps", "srs"))
    rest = re.sub(r"#(0x[0-9a-f]+|\d+)", lambda m: ("#0x%X" if hexadecimal and int(m[1], 0) > 9 else "#%d") % int(m[1], 0), rest)
    return (name + " " + rest).strip()


def refused(word, text):                    # UNPREDICTABLE in ARM's manual, bits that should be one or zero and are not, and big-endian data
    name = WITH_CONDITION[text.split(" ")[0]]
    if (name[1:4] == "xta" or name[1:4] in ("xtb", "xth")) and word & 0x300 or (name == "sel" or name in PARALLEL) and ~word & 0xF00:
        return True
    regs = re.findall(r"\b(?:r\d+|sp|lr|pc)\b", text)
    if "pc" in regs or text == "setend be":
        return True
    if name.startswith("cps"):
        change, mode, bits, number = word >> 18 & 3, word >> 17 & 1, word >> 6 & 7, word & 31
        return change == 1 or (change == 0 and not mode) or (change >= 2) != (bits != 0) or (number not in MODES if mode else number != 0)
    if name.startswith("srs"):
        return word & 31 not in MODES
    if name in ("smlald", "smlaldx", "smlsld", "smlsldx", "umaal"):
        return regs[0] == regs[1]
    if name == "ldrexd":
        return regs[0] == "lr" or word >> 12 & 1 == 1
    if name.startswith("strex"):
        return regs[0] in regs[1:] or (name == "strexd" and (regs[1] == "lr" or word & 1 == 1))
    return False


def rows():
    for since, name, pattern in re.findall(r'INST\((\w+),\s*(\w+),\s*"[^"]*",\s*"([^"]+)"\)', TABLE.read_text()):
        if since == "V6" and name not in ("BXJ", "NOP"):
            yield pattern


def fill(pattern, choose):                  # choose(letter, bits) for each field; a "-" is a field of one bit
    fields = {}
    for letter in dict.fromkeys(pattern):
        if letter not in "01-":
            fields[letter] = choose(letter, pattern.count(letter))
    word, left = 0, {letter: pattern.count(letter) for letter in fields}
    for place, c in enumerate(pattern):
        if c in fields:
            left[c] -= 1
            c = fields[c] >> left[c] & 1
        elif c == "-":
            c = 0xE >> (3 - place) & 1 if place < 4 else choose("-", 1)
        word = word << 1 | int(c)
    return word


def arm_words():
    random.seed(6)
    found = []
    for pattern in rows():
        registers = [r for r in "ndma" if pattern.count(r) == 4]
        def anything(letter, bits):
            return random.choice([14, 14, 14, 0, 1, 8, 10, 13]) if letter == "c" else random.getrandbits(bits)
        def plain(letter, bits, **other):
            return other.get(letter, {"c": 14, "n": 1, "d": 4, "m": 2, "a": 6, "v": 20 if bits > 4 else 9}.get(letter, 0))
        found += [fill(pattern, anything) for _ in range(6)]
        for k, r in enumerate(registers):
            found.append(fill(pattern, lambda letter, bits: plain(letter, bits, **{r: 15})))
            for other in registers[k + 1:]:
                found.append(fill(pattern, lambda letter, bits: plain(letter, bits, **{r: 2, other: 2})))
        example = fill(pattern, plain)      # and its neighbours: one of the fixed bits is another one
        found += [example] + [example ^ 1 << 31 - place for place in range(4, 32) if pattern[place] in "01"]
    found += [0xF1020000 | mode for mode in range(32)] + [0xF96D0500 | mode for mode in range(32)]                  # cps, srs: which modes there are
    found += [0xF1000000 | change << 18 | mode << 17 | bits << 6 | number for change in range(4) for mode in (0, 1) for bits in (0, 1, 2, 4, 6, 7) for number in (0, 0x13)]
    return list(dict.fromkeys(found))


# What the guest is made of: every instruction once on registers that differ, and the forms that have something of their own (shifts, widths, rotations).
def case_words():
    found = []
    for kind in (1, 2, 3, 5, 6, 7):
        found += [0xE6010F12 | kind << 20 | what << 5 for what in (0, 1, 2, 3, 4, 7)]
    found.append(0xE6810FB2)                                                                    # sel
    for op in (0, 2, 3, 4, 6, 7):                                                               # extension, without and with something added
        found += [0xE68F0072 | op << 20 | turn << 10 for turn in range(4)] + [0xE6810072 | op << 20 | turn << 10 for turn in range(4)]
    found += [0xE6BF0F32, 0xE6BF0FB2, 0xE6FF0FB2]                                               # rev, rev16, revsh
    found += [0xE6810012 | n << 7 for n in (0, 1, 8, 16, 31)] + [0xE6810052 | n << 7 for n in (1, 8, 16, 31, 0)]
    for base, widths in ((0xE6A00011, (0, 7, 15, 30, 31)), (0xE6E00011, (0, 1, 8, 16, 31))):    # ssat, usat
        found += [base | w << 16 for w in widths] + [base | 7 << 16 | n << 7 for n in (1, 4, 31)] + [base | 7 << 16 | 1 << 6 | n << 7 for n in (1, 16, 31, 0)]
    found += [0xE6A00F31 | w << 16 for w in range(16)] + [0xE6E00F31 | w << 16 for w in range(16)]          # ssat16, usat16
    found += [0xE780F211, 0xE7803211]
    found += [0xE7000211 | more for more in (0xF000, 0xF020, 0xF040, 0xF060, 0x3000, 0x3020, 0x3040, 0x3060)]
    found += [0xE7410312 | more for more in (0, 0x20, 0x40, 0x60)]
    found += [0xE7500211 | more for more in (0xF000, 0xF020, 0x3000, 0x3020, 0x30C0, 0x30E0)]
    found.append(0xE0410392)                                                                    # umaal
    found += [0xE1910F9F, 0xE1D10F9F, 0xE1F10F9F, 0xE1B14F9F, 0xE1810F92, 0xE1C10F92, 0xE1E10F92, 0xE1A10F92, 0xF57FF01F]
    found += [0xF1080080, 0xF10C0080, 0xF10C00C0, 0xF10800C0, 0xF1020013, 0xF10E0093, 0xF1010000]
    found += [0xF8CD0500 | mode for mode in (0x13, 0x1F)] + [0xF96D0513, 0xF84D0513, 0xF9ED0512, 0xF8BD0A00, 0xF8110A00, 0xF9310A00, 0xF9910A00]
    found += [0xE320F001, 0xE320F002, 0xE320F003, 0xE320F004]
    # registers that are the result as well, and conditions
    found += [0xE6500F90, 0xE6200F31, 0xE6800FB0, 0xE7000010, 0xE700F111, 0x16510F92, 0x06810FB2, 0xC6AF0071]
    return list(dict.fromkeys(found))


THUMB = [0xB200 | n for n in range(0x100)] + [0xB650, 0xB658] + [0xB660 | n for n in range(0x20)] + [0xBA00 | n for n in range(0x100)]


def lines(tool, words, thumb):
    for word, text in zip(words, objdump(tool, words, thumb)):
        if text != "-" and not thumb and refused(word, text):
            text = "-"
        yield word, text


def write(name, head, rows):
    with open(HERE / name, "w", newline="\n") as file:
        file.write("// Made by make_words.py, which says what it is.\n// " + head + "\n")
        file.writelines(rows)


def main():
    tool = sys.argv[1]
    words = list(lines(tool, arm_words(), False))
    write("words.inc", "word, its text on the ARM11", ['{0x%08Xu, "%s"},\n' % row for row in words if row[1] != "-"])
    none = ["0x%08Xu," % word for word, text in words if text == "-"]
    write("none.inc", "words that are none of the instructions of the ARMv6, or one that NUE refuses", [" ".join(none[n:n + 12]) + "\n" for n in range(0, len(none), 12)])
    cases = [("false", word, text) for word, text in lines(tool, case_words(), False)] + [("true", word, text) for word, text in lines(tool, THUMB_CASES, True)]
    assert all(text != "-" for _, _, text in cases), [("%08X" % word) for _, word, text in cases if text == "-"]
    write("cases.inc", "Thumb, word, its text", ['{%s, 0x%08Xu, "%s"},\n' % row for row in cases])
    for word, text in lines(tool, THUMB, True):
        print("%04X %s" % (word, text))


THUMB_CASES = [0xB20A, 0xB24A, 0xB28A, 0xB2CA, 0xBA0A, 0xBA4A, 0xBACA, 0xB212, 0xBA12, 0xB662, 0xB672, 0xB663, 0xB673, 0xB650]
if __name__ == "__main__":
    main()
