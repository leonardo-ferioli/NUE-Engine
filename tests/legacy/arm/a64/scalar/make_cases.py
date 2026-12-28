# Writes cases.inc: small functions of A64 words, and a hash of what they leave in registers, flags and memory for kInputs states of the processor.
#   python make_cases.py                all of it, beside this file
#   python make_cases.py --show 123     what case 123 leaves for each input, to hold against what run.cpp prints when it fails
# The words come from fields that a random generator with a fixed seed picks, with the awkward ones among them: register 31, shifts of 0 and by all but one, fields that wrap.
import pathlib, random, sys
from model import *

INPUTS, FIRST = 16, 0x1000                                          # as in cases.hpp
PLAIN, BASE, ALIGNED, INDEX = range(4)                              # kinds: x1 anything; x1 an address; aligned to 16 bytes; x1 an address and x2 a small index
WORDS = [0, 1, 2, 3, 31, 32, 63, 64, M64, M64 - 1, 1 << 63, (1 << 63) - 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0xFFFFFFFF00000000, 0x8000000080000000, 0x7FFFFFFF7FFFFFFF,
         0x0123456789ABCDEF, 0x00FF00FF00FF00FF, 0xFFFFFFFF80000000, 0xFFFFFFFF7FFFFFFF, 0x5555555555555555]
r = random.Random(20261228)
cases = []


def here(): return FIRST + 4 * sum(len(words) for _, _, words, _ in cases)
def case(name, *steps, kind=PLAIN, data=()):
    assert all(run is not None for _, run in steps)
    cases.append((name, kind, [w for w, _ in steps] + [0xD65F03C0] + list(data), [run for _, run in steps]))
plain = case
def reg(*others): return r.choice([0, 1, 2, 3, 4, *others])
def low(sf): return r.choice([0, 1, width(sf) - 1, r.randrange(width(sf)), r.randrange(width(sf))])


def data_processing(simple=False):                                  # one of each row; `simple`: without sp, for sequences
    sp = () if simple else (31,)
    out = []
    add = lambda name, it: out.append((name, it)) if it[1] else None
    for sf in (0, 1):
        for sub in (0, 1):
            for s in (0, 1):
                name = ("adds", "subs")[sub] if s else ("add", "sub")[sub]
                for imm in (0, 1, 0xFFF, r.randrange(4096)): add(name + " imm", add_sub_imm(sf, sub, s, r.randrange(2), imm, reg(*sp), reg(*(sp if not s else (31,)))))
                for kind in range(3):
                    for _ in range(2): add(name + " shift", add_sub_shift(sf, sub, s, kind, reg(31), low(sf), reg(31), reg(31)))
                for option in range(8): add(name + " ext", add_sub_ext(sf, sub, s, reg(31), option, r.randrange(5), reg(*sp), reg(*(sp if not s else (31,)))))
                add("adc" if not sub else "sbc", add_carry(sf, sub, s, reg(31), reg(31), reg(31)))
        for opc in range(4):
            name = ("and", "orr", "eor", "ands")[opc]
            for size in (2, 4, 8, 16, 32, 64)[:5 + sf]:
                ones, turn = r.randrange(1, size), r.randrange(size)
                add(name + " imm", logical_imm(sf, opc, size == 64, turn, (~(2 * size - 1) & 63 | ones - 1), reg(31), reg(*(sp if opc != 3 else (31,)))))
            for kind in range(4):
                for invert in (0, 1): add(name + " shift", logical_shift(sf, opc, kind, invert, reg(31), low(sf), reg(31), reg(31)))
            add("mov reg", logical_shift(sf, 1, 0, opc & 1, reg(31), 0, 31, reg(31)))
        for opc in (0, 2, 3):
            for hw in range(4 if sf else 2): add("mov wide", move_wide(sf, opc, hw, r.choice([0, 0xFFFF, r.randrange(65536)]), reg(31)))
        top = width(sf) - 1
        for opc in range(3):
            pairs = [(0, top), (0, 7), (0, 15), (0, 0), (top, top), (top, 0), (top, top - 1), (1, 0), (8, 3), (4, 11), (top // 2 + 1, top), (0, 31)] + [(r.randrange(top + 1), r.randrange(top + 1)) for _ in range(6)]
            for turn, last in pairs: add(("sbfm", "bfm", "ubfm")[opc], bit_field(sf, opc, turn, last, reg(31), reg(31)))
        for by in (0, 1, top, r.randrange(top)): add("extr", extract(sf, reg(31), by, reg(31), reg(31)))
        for cond in range(16):
            add("ccmp", compare_if(sf, r.randrange(2), 0, reg(31), cond, reg(31), r.randrange(16)))
            add("ccmp imm", compare_if(sf, r.randrange(2), 1, r.randrange(32), cond, reg(31), r.randrange(16)))
            for op in range(2): add("csel", select(sf, op, r.randrange(2), reg(31), cond, reg(31), reg(31)))
        for minus in (0, 1):
            for a in (31, reg(), reg()): add("madd", multiply(sf, minus, reg(31), a, reg(), reg(31)))
        for is_signed in (0, 1):
            for m in (31, reg(), reg(), reg()): add("div", divide(sf, is_signed, m, reg(), reg()))
        for kind in range(4):
            for _ in range(2): add("shift by register", shift_by_register(sf, kind, reg(31), reg(31), reg()))
        for name in ("rbit", "rev16", "rev", "clz", "cls") + (("rev32",) if sf else ()):
            for _ in range(2): add(name, one_source(sf, name, reg(31), reg()))
    for unsigned in (0, 1):
        for minus in (0, 1):
            for a in (31, reg(), reg()): add("maddl", multiply_long(unsigned, minus, reg(), a, reg(), reg(31)))
        for _ in range(2): add("mulh", multiply_high(unsigned, reg(), reg(), reg()))
    for castagnoli in (0, 1):
        for size in range(4):
            for _ in range(2): add("crc32", crc32(castagnoli, size, reg(31), reg(31), reg()))
    add("mrs nzcv", nzcv(0, reg()))
    add("msr nzcv", nzcv(1, reg()))
    return out


def memory():
    def case(name, *steps, kind=BASE, data=()): plain(name, *steps, kind=kind, data=data)
    kinds = [(0, 1 << size, opc) for size in range(4) for opc in ((0, 1, 2, 3) if size < 2 else (0, 1, 2) if size == 2 else (0, 1))] + [(1, size, opc) for size in (1, 2, 4, 8, 16) for opc in (0, 1)]
    for vector, size, opc in kinds:
        name, t = f"{'v' if vector else 'x'}{8 * size} {('store', 'load', 'load signed', 'load signed w')[opc]}", lambda *more: r.randrange(4) if vector else r.choice([0, 3, 4, 5, *more])
        for n in (1, 31):
            case(name + " offset", single(vector, size, opc, "offset", size * r.randrange(96 // size + 1), n, t(31, 1)))
            case(name + " unscaled", single(vector, size, opc, "unscaled", r.randrange(-48, 48), n, t(31)))
        for mode in ("after", "before"):
            case(name + " " + mode, single(vector, size, opc, mode, r.randrange(-48, 48), 1, t(31)))
            case(name + " " + mode + " sp", single(vector, size, opc, mode, 16 * r.randrange(-3, 3), 31, t(31)))
        if not vector: case(name + " unprivileged", single(vector, size, opc, "unprivileged", r.randrange(-48, 48), 1, t(31)))
        for option in (2, 3, 6, 7):
            for s in (0, 1): case(f"{name} index {option}", single_reg(vector, size, opc, 2, option, s, r.choice([1, 31]), t(31)), kind=INDEX)
        if vector and size == 1: case(name + " index zero", single_reg(vector, size, opc, 31, 3, 0, 1, t()), kind=INDEX)
    for vector, size, sign in ((0, 4, 0), (0, 8, 0), (0, 4, 1), (1, 4, 0), (1, 8, 0), (1, 16, 0)):
        for load in ((1,) if sign else (0, 1)):
            for mode in range(4):
                if mode == 0 and sign: continue
                for n in (1, 31):
                    t, u = r.sample([0, 1, 2, 3] if vector else [0, 3, 4, 5, 31], 2)
                    by = r.randrange(-3, 4) * 16 if n == 31 or size == 16 else size * r.randrange(-48 // size, 48 // size)
                    case(f"pair {8 * size}{'v' if vector else 'x'}{' signed' if sign else ''} {('store', 'load')[load]} {mode}", pair(vector, size, sign, load, mode, by, n, t, u))
            if not vector and load:                                                               # the base among the registers that are loaded, which only the form without writing it allows
                case("pair into its base", pair(vector, size, sign, load, 2, 8, 1, 1, 3))
                case("pair into its base", pair(vector, size, sign, load, 2, 8, 1, 3, 1))
    case("dc zva", zero_block(1))
    for word in (0xF9800020, 0xF8804020, 0xF8A24820, 0xD8000040): case("prfm", (word, lambda c: 0))
    for vector, size, sign in ((0, 4, 0), (0, 8, 0), (0, 4, 1), (1, 4, 0), (1, 8, 0), (1, 16, 0)):     # from the read-only part of the image, and from behind the function
        case("literal", literal(vector, size, sign, here(), DATA + 4 * r.randrange(1000), r.randrange(4)))
        value = [r.getrandbits(32) | 0x80000001 for _ in range(4)]
        behind = int.from_bytes(b"".join(v.to_bytes(4, "little") for v in value)[:size], "little")
        t = r.randrange(4)
        word, _ = literal(vector, size, sign, here(), here() + 8, t)
        def run(c, vector=vector, size=size, sign=sign, behind=behind, t=t):
            if vector: c.v[t] = behind
            else: c.set(t, signed(behind, 32) if sign else behind)
        case("literal behind", (word, run), data=value)


def atomics():
    for size in range(4):
        for _ in range(2):
            n = r.choice([1, 31])
            case("ldar", ordered(1, r.randrange(2), size, n, reg(31)), kind=ALIGNED)
            case("stlr", ordered(0, r.randrange(2), size, n, reg(31)), kind=ALIGNED)
            case("ldapr", load_rcpc(size, n, reg(31)), kind=ALIGNED)
        for op in range(9):
            for order in range(4): case(("ldadd", "ldclr", "ldeor", "ldset", "ldsmax", "ldsmin", "ldumax", "ldumin", "swp")[op], read_change_write(op, size, order, reg(31), r.choice([1, 31]), r.choice([0, 3, 4, 31])),
                                        kind=ALIGNED)
        for order in range(4):
            case("cas other", compare_swap(size, order >> 1, order & 1, r.choice([0, 3, 31]), 1, reg(31)), kind=ALIGNED)
            case("cas same", single(0, 1 << size, 1, "offset", 0, 1, 3), compare_swap(size, order >> 1, order & 1, 3, 1, r.choice([0, 2, 31])), kind=ALIGNED)
            l, s = order >> 1, order & 1
            again = (0x35FFFFA0 | 4, lambda c: 0)                                                 # cbnz w4: back to the ldxr, which the processor may ask for
            case("exclusive", load_exclusive(size, l, 1, 3), add_sub_shift(1, 0, 0, 0, 2, 0, 3, 5), store_exclusive(size, s, 4, 1, 5), again, kind=ALIGNED)
    for sf in (0, 1):
        for order in range(4):
            l, s = order >> 1, order & 1
            case("casp other", compare_swap_pair(sf, l, s, r.choice([2, 4, 6]), 1, 0), kind=ALIGNED)
            case("casp same", pair(0, 8 if sf else 4, 0, 1, 2, 0, 1, 4, 5), compare_swap_pair(sf, l, s, 4, 1, 2), kind=ALIGNED)
            again = (0x35FFFF80 | 6, lambda c: 0)
            case("exclusive pair", load_exclusive_pair(sf, l, 1, 3, 4), add_sub_shift(1, 0, 0, 0, 2, 0, 3, 5), logical_shift(1, 2, 0, 0, 2, 0, 4, 7), store_exclusive_pair(sf, s, 6, 1, 5, 7), again, kind=ALIGNED)
    for size in range(4):
        case("no reservation", clear_exclusive(), store_exclusive(size, 0, 3, 1, 2), kind=ALIGNED)
        case("lost reservation", load_exclusive(size, 1, 1, 0), clear_exclusive(), store_exclusive(size, 1, 3, 1, 2), kind=ALIGNED)
        case("spent reservation", load_exclusive(size, 0, 1, 0), store_exclusive(size, 0, 3, 1, 0), store_exclusive(size, 0, 4, 1, 2), kind=ALIGNED)
    case("lost pair", load_exclusive_pair(1, 0, 1, 0, 3), clear_exclusive(), store_exclusive_pair(1, 0, 4, 1, 2, 5), kind=ALIGNED)


def addresses():
    for target in (0, FIRST, here(), here() + 7, DATA + 5, 0x7FFFF): case("adr", address_of(0, here(), target, r.randrange(4)))
    for target in (0, FIRST, DATA, DATA + 0xFFF, 0x123456): case("adrp", address_of(1, here(), target & ~0xFFF, r.randrange(4)))


def sequences(count):                                               # straight lines and branches forward, with addresses and numbers that the recompiler follows
    for _ in range(count):
        pool = [it for _, it in data_processing(simple=True)]
        steps, at = [], here()
        def put(it): steps.append(it)
        while len(steps) < 14:
            what, d = r.randrange(10), r.randrange(6)
            if what < 5: put(r.choice(pool))
            elif what == 5:
                put(move_wide(1, r.choice([0, 2]), r.randrange(4), r.randrange(65536), d))
                for hw in r.sample(range(4), r.randrange(4)): put(move_wide(r.choice([1, 1, 0]) if hw < 2 else 1, 3, hw, r.randrange(65536), d))
            elif what in (6, 7):                                    # adrp, something between, add or load
                target = DATA + r.randrange(DATA_BYTES - 32)
                put(address_of(1, at + 4 * len(steps), target & ~0xFFF, d))
                if r.randrange(2): put(r.choice([it for it in pool if it[0] & 31 != d]))
                e = r.choice([e for e in range(6) if e != d])
                if r.randrange(2): put(single(r.randrange(2), 8, 1, "offset", target & 0xFF8, d, r.randrange(4)))
                else:
                    put(add_sub_imm(1, 0, 0, 0, target & 0xFFF, d, d))
                    if r.randrange(2): put(single(0, r.choice([1, 2, 4]), r.choice([1, 2]), "unscaled", r.randrange(16), d, e))
                    if r.randrange(2): put(pair(0, 8, 0, 1, 2, 8, d, *r.choice([(d, e), (e, d)])))
            elif what == 8: put(logical_shift(1, 1, 0, 0, r.randrange(6), 0, 31, d))
            else: put(branch_if(*r.choice([("b", 2), ("b.cond", 2, r.randrange(16)), ("cb", 2, r.randrange(2), r.randrange(2), r.randrange(6)), ("tb", 2, r.randrange(2), r.randrange(64), r.randrange(6))]))); put(r.choice(pool))
        case("sequence", *steps)


def start(index, turn, kind):
    n, c = Random(index << 8 | turn), State()
    def value():
        v = n.next()
        return WORDS[(v >> 8) % len(WORDS)] if v & 3 else n.next()
    c.x = [value() for _ in range(8)]
    c.sp = WINDOW + 64 + 16 * (n.next() & 3)
    c.nzcv = n.next() & 15
    c.v = [n.next() | n.next() << 64 for _ in range(4)]
    c.memory = bytearray(b"".join(n.next().to_bytes(8, "little") for _ in range(WINDOW_BYTES // 8)))
    base = n.next()
    if kind != PLAIN: c.x[1] = WINDOW + 64 + (base & (0x30 if kind == ALIGNED else 63))
    if kind == INDEX: c.x[2] = index_register(cases[index][2][0], n.next())
    return c
def index_register(word, v):                                        # -3 to 3 in as many bits as the form reads, and dirt above them
    small = (v & 3) if not word >> 15 & 1 and not word >> 13 & 1 else (v % 7) - 3
    return small & M64 if word >> 13 & 1 else (v & 0xFFFFFFFF00000000) | (small & 0xFFFFFFFF)


def finish(c):
    words = [*c.x, c.sp, c.nzcv, *[w for v in c.v for w in (v & M64, v >> 64)], *[int.from_bytes(c.memory[at:at + 8], "little") for at in range(0, WINDOW_BYTES, 8)]]
    h = 0xCBF29CE484222325
    for w in words:
        h = (h ^ w) * 0x100000001B3 & M64
        h ^= h >> 29
    return h


def run(index, turn):
    c, runs, at = start(index, turn, cases[index][1]), cases[index][3], 0
    while at < len(runs): at += 1 + (runs[at](c) or 0)
    return c


def main():
    for name, it in data_processing(): case(name, it)
    memory()
    atomics()
    addresses()
    sequences(250)
    if len(sys.argv) == 3 and sys.argv[1] == "--show":
        index = int(sys.argv[2])
        print(cases[index][0], " ".join(f"{w:08x}" for w in cases[index][2]))
        for turn in range(INPUTS):
            c = run(index, turn)
            print(f"  {turn}: {finish(c):016x} x", " ".join(f"{v:x}" for v in c.x), f"sp {c.sp:x} nzcv {c.nzcv:x} v", " ".join(f"{v >> 64:x}:{v & M64:x}" for v in c.v))
        return
    out = ["// Written by make_cases.py. The name, the kind, the hash of the results, the words of the function.\n"]
    for index, (name, kind, words, _) in enumerate(cases):
        total = 0
        for turn in range(INPUTS): total = (total * 0x9E3779B97F4A7C15 + finish(run(index, turn))) & M64
        out.append(f'CASE("{name}", {kind}, 0x{total:016X}ull, {", ".join(f"0x{w:08X}" for w in words)})\n')
    (pathlib.Path(__file__).parent / "cases.inc").write_text("".join(out), newline="\n")
    print(len(cases), "cases,", sum(len(c[2]) for c in cases), "words, up to", max(len(c[2]) for c in cases), "in one; the code ends at", hex(here()))


main()
