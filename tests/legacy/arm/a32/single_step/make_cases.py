# Picks 64 of the 50,000 cases in each file of SingleStepTests/ARM7TDMI (commit e3097d88d428752736b949d94c094d5da50f0db6, MIT) for the test in this folder:
#
#   python make_cases.py <clone>/v1 ../third_party/singlesteptests/cases.bin
#
# Run once; what it wrote is in the tree. The cases are copied as they are. In front of them: the word NAME below, the number of files, and for each file 32 bytes of name,
# the number of its cases and their size in bytes.
#
# The choice: one case for each reason in asides.hpp that a file has (they are not run; they show that the reason exists); one for each of the shapes in notable(), which
# are rare or go wrong easily; and the others so that every form of an instruction in the file comes in turn. Half of those have a condition that holds.
import random
import struct
import sys
from pathlib import Path

NAME, COUNT, SOURCE = 0x53535441, 64, 0xD33DBAE0


def data_processing(w):
    return not w >> 26 & 3 and not (not w >> 25 & 1 and w & 0x90 == 0x90) and w & 0x01900000 != 0x01000000


def aside(thumb, w, pc, state):
    """asides.hpp in Python: why a case says nothing about recompiled code, or None."""
    rn, rd, rs, rm = w >> 16 & 15, w >> 12 & 15, w >> 8 & 15, w & 15
    if thumb:
        if w >> 8 == 0xDE: return "undefined branch"
        if w >> 8 == 0x47 and w & 0x87: return "fields"
        if (w & 0xF0FF) == 0xC000 or (w & 0xF7FF) == 0xB400: return "no registers"
        if (w & 0xFF87) == 0x4587: return "cmp pc"
        if w == 0x44FF: return "add pc, pc"
        return "bx pc" if w == 0x4778 and pc & 2 else None
    p, writeback, user = w >> 24 & 1, not w >> 24 & 1 or w >> 21 & 1, not w >> 24 & 1 and w >> 21 & 1
    if (w & 0x0FBFF000) == 0x010FF000: return "mrs pc"
    if (w & 0x0F0000F0) == 0x90:
        if 15 in (rn, rd, rs, rm): return "multiplication of pc"
        if (w & 0x0FE00000) == 0 and rd: return "fields"
        return "one register" if w >> 23 & 1 and rn == rd else None
    if (w & 0x0FB000F0) == 0x01000090: return "swp at pc" if rn == 15 else "swp of pc" if 15 in (rd, rm) else None
    if (w & 0x0E000090) == 0x90:                                    # halfwords and signed bytes
        if user: return "user halfword"
        if not w >> 22 & 1 and rs: return "fields"
        if rn == 15 and writeback: return "halfword moves pc"
        if rd == 15: return "pc is no byte"
        return "pc as offset" if not w >> 22 & 1 and rm == 15 else None
    if w >> 26 & 3 == 1:
        if rn == 15 and writeback: return "transfer moves pc"
        if w >> 25 & 1 and rm == 15: return "pc as offset"
        return "pc is no byte" if rd == 15 and (w >> 22 & 1 or user) else None
    if w >> 25 & 7 == 4: return ("ldm at pc" if w >> 20 & 1 else "stm at pc") if rn == 15 else None if w & 0xFFFF else "no registers"
    if (w & 0x0FB0FFF0) == 0x0120F000:
        if rm == 15: return "msr of pc"
        if not rn: return "msr of nothing"
        mode = state[31] & 31
        v = state[16 + rm - 8] if mode == 0x11 and rm >= 8 else state[{0x13: 23, 0x17: 25, 0x12: 27, 0x1B: 29}[mode] + rm - 13] if rm >= 13 and mode not in (0x10, 0x11, 0x1F) else state[rm]
        return "msr to Thumb" if not w >> 22 & 1 and rn & 1 and mode != 0x10 and v >> 5 & 1 and holds(w >> 28, state[31]) else None
    if (w & 0x0FFFF000) == 0x0360F000: return "msr of nothing"
    if data_processing(w):
        op = w >> 21 & 15
        if (8 <= op < 12 and rd) or (op in (13, 15) and rn): return "fields"
        if not w >> 25 & 1 and w >> 4 & 1 and rs == 15: return "shift by pc"
    return None


def banked(mode, n):
    return 8 <= n < 15 if mode == 0x11 else 13 <= n < 15 and mode in (0x12, 0x13, 0x17, 0x1B)


def notable(thumb, w, state):
    """Shapes that must be among the chosen ones, of cases whose condition holds."""
    rn, rd, rs, rm, mode = w >> 16 & 15, w >> 12 & 15, w >> 8 & 15, w & 15, state[31] & 31
    exception = mode not in (0x10, 0x1F)
    if thumb:
        base, listed = w >> 8 & 7, w & 0xFF
        if w >> 12 == 12 and listed >> base & 1: return ["base in the list", w >> 11 & 1, bool(listed & ((1 << base) - 1))]
        return ["pc"] if w >> 8 == 0xBD else None
    if w >> 25 & 7 == 4:
        load, listed, writeback, user = w >> 20 & 1, w & 0xFFFF, w >> 21 & 1, w >> 22 & 1
        if user and load and listed >> 15: return ["exception return", exception, writeback]
        if user and writeback and banked(mode, rn): return ["user registers, base of the mode", load, listed >> rn & 1]
        if user and exception: return ["user registers", load]
        return ["base in the list", load, writeback, bool(listed & ((1 << rn) - 1))] if listed >> rn & 1 else ["pc", load] if listed >> 15 else None
    if w >> 26 & 3 == 1 or (w & 0x0E000090) == 0x90 and w & 0x60:
        if rd == 15: return ["pc", w >> 20 & 1]
        return ["base is the register", w >> 20 & 1] if rn == rd and (not w >> 24 & 1 or w >> 21 & 1) else None
    if data_processing(w):
        if rd == 15 and w >> 20 & 1: return ["exception return", exception, (w >> 21 & 15) in (5, 6, 7)]
        if not w >> 25 & 1 and w >> 4 & 1:
            amount = state[rs] & 255
            if rs < 8 and amount in (0, 32) or 15 in (rn, rm): return ["amount", amount if amount in (0, 32) else -1, w >> 5 & 3, 15 in (rn, rm)]
        return ["pc"] if rd == 15 else None
    return None


def holds(cond, cpsr):
    n, z, c, v = (cpsr >> b & 1 for b in (31, 30, 29, 28))
    return bool((z, not z, c, not c, n, not n, v, not v, c and not z, not c or z, n == v, n != v, not z and n == v, z or n != v, 1, 0)[cond])


def cases(path):
    data = path.read_bytes()
    assert struct.unpack_from("<I", data)[0] == SOURCE
    at = 8
    for _ in range(struct.unpack_from("<I", data, 4)[0]):
        size = struct.unpack_from("<I", data, at)[0]
        yield data[at:at + size]
        at += size
    assert at == len(data)


def choose(path):
    rng = random.Random(path.name)
    others, rare, sorts = {}, {}, {True: {}, False: {}}
    for n, case in enumerate(cases(path)):
        state = struct.unpack_from("<37I", case, 12)
        word, pc = struct.unpack_from("<2I", case, len(case) - 8)
        thumb = state[31] >> 5 & 1
        why = aside(thumb, word, pc, state)
        if why:
            others.setdefault(why, []).append((n, case))
            continue
        runs = holds(word >> 28, state[31]) if not thumb else word >> 12 != 13 or word >> 8 == 0xDF or holds(word >> 8 & 15, state[31])
        label = notable(thumb, word, state) if runs else None
        if label: rare.setdefault(str(label), []).append((n, case))
        form = word >> 6 if thumb else (word >> 16 & 0xFF0) | (word >> 4 & 15)
        sorts[runs].setdefault(form, []).append((n, case))
    out = [rng.choice(l) for _, l in sorted(others.items())] if any(sorts.values()) else rng.sample(next(iter(others.values())), COUNT)
    out += [rng.choice(l) for _, l in sorted(rare.items())]
    both = all(sorts.values())
    for runs in (True, False):                                      # a sort at a time, one of each form, until there are enough
        want = COUNT if not both or not runs else len(out) + (COUNT - len(out)) // 2
        forms = [rng.sample(l, min(len(l), COUNT)) for _, l in sorted(sorts[runs].items())]
        rng.shuffle(forms)
        while len(out) < want and any(forms):
            for f in forms:
                if f and len(out) < want and f[-1] not in out: out.append(f[-1])
                if f: f.pop()
    assert len(out) == COUNT
    return [case for _, case in sorted(out)], len(others), len(rare)


def main():
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    files = sorted(source.glob("*.json.bin"))
    out = struct.pack("<2I", NAME, len(files))
    for path in files:
        chosen, reasons, shapes = choose(path)
        body = b"".join(chosen)
        out += struct.pack("<32s2I", path.name[:-9].encode(), len(chosen), len(body)) + body
        print(f"{path.name[:-9]}: {len(chosen)} cases, {reasons} reasons to leave some out, {shapes} notable shapes")
    target.write_bytes(out)
    print(len(out), "bytes")


if __name__ == "__main__":
    main()
