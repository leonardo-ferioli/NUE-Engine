# The integer, memory and atomic instructions of A64 as the manual's pseudocode has them, for the expected results in cases.inc. Written apart from the recompiler: here an
# instruction is made from its fields, and what it does stands beside its encoding. On an arm64 machine run.cpp also holds the results against the processor.
M64 = (1 << 64) - 1
IMAGE, WINDOW, WINDOW_BYTES = 0x6100000000, 0x6000000000, 256      # where run.cpp maps the image and the memory that the cases write
DATA, DATA_BYTES = 0x80000, 4096                                    # read-only, in the image


class Random:                                                       # splitmix64, as in cases.hpp
    def __init__(self, seed): self.s = seed & M64
    def next(self):
        self.s = (self.s + 0x9E3779B97F4A7C15) & M64
        z = self.s
        z = ((z ^ z >> 30) * 0xBF58476D1CE4E5B9) & M64
        z = ((z ^ z >> 27) * 0x94D049BB133111EB) & M64
        return z ^ z >> 31


_data = Random(0xDA7A)
CONSTANTS = b"".join(_data.next().to_bytes(8, "little") for _ in range(DATA_BYTES // 8))


class State:
    def __init__(self): self.x = [0] * 8; self.sp = 0; self.nzcv = 0; self.v = [0] * 4; self.memory = bytearray(WINDOW_BYTES); self.monitor = None
    def get(self, n, wide=True): return 0 if n == 31 else self.x[n] & (M64 if wide else 0xFFFFFFFF)
    def get_sp(self, n, wide=True): return (self.sp if n == 31 else self.x[n]) & (M64 if wide else 0xFFFFFFFF)
    def set(self, n, v, wide=True):
        if n != 31: self.x[n] = v & (M64 if wide else 0xFFFFFFFF)
    def set_sp(self, n, v, wide=True):
        v &= M64 if wide else 0xFFFFFFFF
        if n == 31: self.sp = v
        else: self.x[n] = v
    def load(self, a, size):
        a &= M64
        if WINDOW <= a and a + size <= WINDOW + WINDOW_BYTES: return int.from_bytes(self.memory[a - WINDOW:a - WINDOW + size], "little")
        assert IMAGE + DATA <= a and a + size <= IMAGE + DATA + DATA_BYTES, hex(a)
        return int.from_bytes(CONSTANTS[a - IMAGE - DATA:a - IMAGE - DATA + size], "little")
    def store(self, a, size, v):
        a &= M64
        assert WINDOW <= a and a + size <= WINDOW + WINDOW_BYTES, hex(a)
        self.memory[a - WINDOW:a - WINDOW + size] = (v & ((1 << 8 * size) - 1)).to_bytes(size, "little")
    def condition(self, cond):
        n, z, c, v = self.nzcv >> 3 & 1, self.nzcv >> 2 & 1, self.nzcv >> 1 & 1, self.nzcv & 1
        r = [z == 1, c == 1, n == 1, v == 1, c == 1 and z == 0, n == v, n == v and z == 0, True][cond >> 1]
        return (not r) if cond & 1 and cond != 15 else r


def signed(v, bits): v &= (1 << bits) - 1; return v - (1 << bits) if v >> (bits - 1) else v
def width(sf): return 64 if sf else 32


def add_with_carry(a, b, carry, bits):
    m = (1 << bits) - 1
    unsigned, exact = a + b + carry, signed(a, bits) + signed(b, bits) + carry
    r = unsigned & m
    return r, (r >> (bits - 1)) << 3 | (r == 0) << 2 | (r != unsigned) << 1 | (signed(r, bits) != exact)


def shift(v, kind, by, bits):
    m = (1 << bits) - 1
    if kind == 0: return v << by & m
    if kind == 1: return v >> by
    if kind == 2: return signed(v, bits) >> by & m
    return (v >> by | v << (bits - by)) & m


def extend(v, option, by):
    bits = 8 << (option & 3)
    v &= (1 << bits) - 1
    return (signed(v, bits) if option & 4 else v) << by & M64


def bit_mask(n, immr, imms, bits):                                  # None: the encoding is reserved
    text = f"{n:b}{imms ^ 63:06b}"
    if "1" not in text: return None
    length = len(text) - 1 - text.index("1") if n else 5 - text[1:].index("1")
    if length < 1 or (1 << length) > bits: return None
    size = 1 << length
    s, r = imms & (size - 1), immr & (size - 1)
    if s == size - 1: return None
    element = shift((1 << (s + 1)) - 1, 3, r, size)
    return sum(element << at for at in range(0, bits, size))


# ---- every function below: fields -> (word, what it does to a state). `sf` is 1 for X registers
def add_sub_imm(sf, sub, s, sh, imm, n, d):
    def run(c):
        b = imm << 12 * sh
        r, f = add_with_carry(c.get_sp(n, sf), b ^ (1 << width(sf)) - 1 if sub else b, sub, width(sf))
        if s: c.nzcv = f; c.set(d, r, sf)
        else: c.set_sp(d, r, sf)
    return sf << 31 | sub << 30 | s << 29 | 0x11000000 | sh << 22 | imm << 10 | n << 5 | d, run


def add_sub_shift(sf, sub, s, kind, m, by, n, d):
    def run(c):
        b = shift(c.get(m, sf), kind, by, width(sf))
        r, f = add_with_carry(c.get(n, sf), b ^ (1 << width(sf)) - 1 if sub else b, sub, width(sf))
        if s: c.nzcv = f
        c.set(d, r, sf)
    return sf << 31 | sub << 30 | s << 29 | 0x0B000000 | kind << 22 | m << 16 | by << 10 | n << 5 | d, run


def add_sub_ext(sf, sub, s, m, option, by, n, d):
    def run(c):
        b = extend(c.get(m), option, by) & (1 << width(sf)) - 1
        r, f = add_with_carry(c.get_sp(n, sf), b ^ (1 << width(sf)) - 1 if sub else b, sub, width(sf))
        if s: c.nzcv = f; c.set(d, r, sf)
        else: c.set_sp(d, r, sf)
    return sf << 31 | sub << 30 | s << 29 | 0x0B200000 | m << 16 | option << 13 | by << 10 | n << 5 | d, run


def _logic(opc, a, b): return a & b if opc in (0, 3) else a | b if opc == 1 else a ^ b
def _logic_flags(r, bits): return (r >> (bits - 1)) << 3 | (r == 0) << 2


def logical_imm(sf, opc, n_bit, immr, imms, n, d):
    v = bit_mask(n_bit, immr, imms, width(sf))
    def run(c):
        r = _logic(opc, c.get(n, sf), v)
        if opc == 3: c.nzcv = _logic_flags(r, width(sf)); c.set(d, r, sf)
        else: c.set_sp(d, r, sf)
    return sf << 31 | opc << 29 | 0x12000000 | n_bit << 22 | immr << 16 | imms << 10 | n << 5 | d, run if v is not None else None


def logical_shift(sf, opc, kind, invert, m, by, n, d):
    def run(c):
        b = shift(c.get(m, sf), kind, by, width(sf))
        r = _logic(opc, c.get(n, sf), b ^ (1 << width(sf)) - 1 if invert else b)
        if opc == 3: c.nzcv = _logic_flags(r, width(sf))
        c.set(d, r, sf)
    return sf << 31 | opc << 29 | 0x0A000000 | kind << 22 | invert << 21 | m << 16 | by << 10 | n << 5 | d, run


def move_wide(sf, opc, hw, imm, d):                                 # 0 movn, 2 movz, 3 movk
    def run(c):
        v = imm << 16 * hw
        c.set(d, ~v if opc == 0 else v if opc == 2 else c.get(d, sf) & ~(0xFFFF << 16 * hw) | v, sf)
    return sf << 31 | opc << 29 | 0x12800000 | hw << 21 | imm << 5 | d, run


def bit_field(sf, opc, r, s, n, d):                                 # 0 sbfm, 1 bfm, 2 ubfm
    def run(c):
        bits, a = width(sf), c.get(n, sf)
        if s >= r: field, low, count = a >> r, 0, s - r + 1
        else: field, low, count = a, bits - r, s + 1
        field &= (1 << count) - 1
        if opc == 0: v = signed(field, count) << low
        elif opc == 2: v = field << low
        else: v = c.get(d, sf) & ~(((1 << count) - 1) << low) | field << low
        c.set(d, v, sf)
    return sf << 31 | opc << 29 | 0x13000000 | sf << 22 | r << 16 | s << 10 | n << 5 | d, run


def extract(sf, m, by, n, d):
    def run(c): c.set(d, (c.get(n, sf) << width(sf) | c.get(m, sf)) >> by, sf)
    return sf << 31 | 0x13800000 | sf << 22 | m << 16 | by << 10 | n << 5 | d, run


def add_carry(sf, sub, s, m, n, d):
    def run(c):
        b = c.get(m, sf)
        r, f = add_with_carry(c.get(n, sf), b ^ (1 << width(sf)) - 1 if sub else b, c.nzcv >> 1 & 1, width(sf))
        if s: c.nzcv = f
        c.set(d, r, sf)
    return sf << 31 | sub << 30 | s << 29 | 0x1A000000 | m << 16 | n << 5 | d, run


def compare_if(sf, sub, imm, m, cond, n, flags):
    def run(c):
        if not c.condition(cond): c.nzcv = flags; return
        b = m if imm else c.get(m, sf)
        c.nzcv = add_with_carry(c.get(n, sf), b ^ (1 << width(sf)) - 1 if sub else b, sub, width(sf))[1]
    return sf << 31 | sub << 30 | 0x3A400000 | m << 16 | cond << 12 | imm << 11 | n << 5 | flags, run


def select(sf, op, o2, m, cond, n, d):                              # csel, csinc, csinv, csneg
    def run(c):
        v = c.get(n, sf)
        if not c.condition(cond):
            v = c.get(m, sf)
            if op: v = ~v
            if o2: v += 1
        c.set(d, v, sf)
    return sf << 31 | op << 30 | 0x1A800000 | m << 16 | cond << 12 | o2 << 10 | n << 5 | d, run


def multiply(sf, minus, m, a, n, d):
    def run(c):
        p = c.get(n, sf) * c.get(m, sf)
        c.set(d, c.get(a, sf) + (-p if minus else p), sf)
    return sf << 31 | 0x1B000000 | m << 16 | minus << 15 | a << 10 | n << 5 | d, run


def multiply_long(unsigned, minus, m, a, n, d):
    def run(c):
        p = c.get(n, False) * c.get(m, False) if unsigned else signed(c.get(n), 32) * signed(c.get(m), 32)
        c.set(d, c.get(a) + (-p if minus else p))
    return 0x9B200000 | unsigned << 23 | m << 16 | minus << 15 | a << 10 | n << 5 | d, run


def multiply_high(unsigned, m, n, d):
    def run(c): c.set(d, (c.get(n) * c.get(m) if unsigned else signed(c.get(n), 64) * signed(c.get(m), 64)) >> 64)
    return 0x9B407C00 | unsigned << 23 | m << 16 | n << 5 | d, run


def divide(sf, is_signed, m, n, d):
    def run(c):
        a, b = c.get(n, sf), c.get(m, sf)
        if is_signed: a, b = signed(a, width(sf)), signed(b, width(sf))
        q = 0 if b == 0 else abs(a) // abs(b)
        c.set(d, -q if (a < 0) != (b < 0) else q, sf)
    return sf << 31 | 0x1AC00800 | is_signed << 10 | m << 16 | n << 5 | d, run


def shift_by_register(sf, kind, m, n, d):
    def run(c): c.set(d, shift(c.get(n, sf), kind, c.get(m, sf) % width(sf), width(sf)), sf)
    return sf << 31 | 0x1AC02000 | kind << 10 | m << 16 | n << 5 | d, run


def _swap(v, bits, unit): return sum(int.from_bytes((v >> at & (1 << unit) - 1).to_bytes(unit // 8, "little"), "big") << at for at in range(0, bits, unit))


def one_source(sf, name, n, d):
    code = {"rbit": 0, "rev16": 1, "rev32": 2, "rev": 3 if sf else 2, "clz": 4, "cls": 5}[name]
    def run(c):
        bits, v = width(sf), c.get(n, sf)
        text = f"{v:0{bits}b}"
        if name == "rbit": r = int(text[::-1], 2)
        elif name == "clz": r = bits - v.bit_length()
        elif name == "cls": r = len(text) - len(text.lstrip(text[0])) - 1
        else: r = _swap(v, bits, {"rev16": 16, "rev32": 32, "rev": bits}[name])
        c.set(d, r, sf)
    return sf << 31 | 0x5AC00000 | code << 10 | n << 5 | d, run


def crc32(castagnoli, size, m, n, d):
    polynomial = 0x82F63B78 if castagnoli else 0xEDB88320
    def run(c):
        v = c.get(n, False)
        for at in range(8 << size):
            v ^= c.get(m) >> at & 1
            v = v >> 1 ^ (polynomial if v & 1 else 0)
        c.set(d, v)
    return (size == 3) << 31 | 0x1AC04000 | castagnoli << 12 | size << 10 | m << 16 | n << 5 | d, run


def nzcv(write, t):
    def run(c):
        if write: c.nzcv = c.get(t) >> 28 & 15
        else: c.set(t, c.nzcv << 28)
    return (0xD51B4200 if write else 0xD53B4200) | t, run


# ---- of the program counter: `at` is the offset of the instruction in the image
def address_of(page, at, target, d):
    by = (target >> 12) - (at >> 12) if page else target - at
    def run(c): c.set(d, IMAGE + target)
    return page << 31 | (by & 3) << 29 | 0x10000000 | (by >> 2 & 0x7FFFF) << 5 | d, run


# ---- branches forward: `run` answers how many instructions to pass over
def branch_if(kind, by, *f):
    if kind == "b": return 0x14000000 | by, lambda c: by - 1
    if kind == "b.cond": return 0x54000000 | by << 5 | f[0], lambda c: by - 1 if c.condition(f[0]) else 0
    if kind == "cb": sf, nonzero, t = f; return sf << 31 | 0x34000000 | nonzero << 24 | by << 5 | t, lambda c: by - 1 if (c.get(t, sf) != 0) == bool(nonzero) else 0
    nonzero, bit, t = f
    return (bit >> 5) << 31 | 0x36000000 | nonzero << 24 | (bit & 31) << 19 | by << 5 | t, lambda c: by - 1 if (c.get(t) >> bit & 1) == nonzero else 0


# ---- memory
def _move(c, vector, size, opc, t, a):                              # opc: 0 store, 1 load, 2 with sign to 64 bits, 3 with sign to 32
    if vector:
        if opc: c.v[t] = c.load(a, size)
        else: c.store(a, size, c.v[t])
    elif opc == 0: c.store(a, size, c.get(t))
    else:
        v = c.load(a, size)
        c.set(t, v if opc == 1 else signed(v, 8 * size), opc != 3)


def _single(vector, size, opc):                                     # size in bytes
    return ({1: 0, 2: 1, 4: 2, 8: 3, 16: 0}[size] << 30) | vector << 26 | ((opc | 2 if size == 16 else opc) << 22)


def single(vector, size, opc, mode, imm, n, t):                     # mode: "offset" (scaled, unsigned), "unscaled", "after", "before", "unprivileged"
    def run(c):
        base = c.get_sp(n)
        _move(c, vector, size, opc, t, base if mode == "after" else base + imm)
        if mode in ("after", "before"): c.set_sp(n, base + imm)
    if mode == "offset": word = 0x39000000 | imm // size << 10
    else: word = 0x38000000 | (imm & 0x1FF) << 12 | {"unscaled": 0, "after": 1, "unprivileged": 2, "before": 3}[mode] << 10
    return word | _single(vector, size, opc) | n << 5 | t, run


def single_reg(vector, size, opc, m, option, s, n, t):
    def run(c): _move(c, vector, size, opc, t, c.get_sp(n) + extend(c.get(m), option, {1: 0, 2: 1, 4: 2, 8: 3, 16: 4}[size] if s else 0))
    return 0x38200800 | _single(vector, size, opc) | m << 16 | option << 13 | s << 12 | n << 5 | t, run


def literal(vector, size, sign, at, target, t):
    def run(c): _move(c, vector, size, 2 if sign else 1, t, IMAGE + target)
    code = {4: 0, 8: 1, 16: 2}[size] if vector else 2 if sign else {4: 0, 8: 1}[size]
    return code << 30 | 0x18000000 | vector << 26 | ((target - at) >> 2 & 0x7FFFF) << 5 | t, run


def pair(vector, size, sign, load, mode, imm, n, t, u):             # mode: 0 without a hint, 1 after, 2 offset, 3 before
    def run(c):
        base = c.get_sp(n)
        a, opc = base if mode == 1 else base + imm, 0 if not load else 2 if sign else 1
        if load:
            first, second = c.load(a, size), c.load(a + size, size)
            for r, v in ((t, first), (u, second)):
                if vector: c.v[r] = v
                else: c.set(r, signed(v, 32) if sign else v)
        else: _move(c, vector, size, opc, t, a); _move(c, vector, size, opc, u, a + size)
        if mode & 1: c.set_sp(n, base + imm)
    code = {4: 0, 8: 1, 16: 2}[size] if vector else 1 if sign else {4: 0, 8: 2}[size]
    return code << 30 | 0x28000000 | vector << 26 | mode << 23 | load << 22 | (imm // size & 0x7F) << 15 | u << 10 | n << 5 | t, run


def zero_block(t):
    def run(c): c.store(c.get(t) & ~63, 64, 0)
    return 0xD50B7420 | t, run


# ---- atomics
def ordered(load, plain, size, n, t):                               # ldar, stlr; plain: ldlar, stllr
    def run(c): _move(c, 0, 1 << size, load, t, c.get_sp(n))
    return size << 30 | 0x089F7C00 | load << 22 | (not plain) << 15 | n << 5 | t, run


def load_rcpc(size, n, t):
    def run(c): _move(c, 0, 1 << size, 1, t, c.get_sp(n))
    return size << 30 | 0x38BFC000 | n << 5 | t, run


def read_change_write(op, size, order, s, n, t):                    # op: 0 add, clear, xor, set, smax, smin, umax, umin; 8 swap
    def run(c):
        bits = 8 << size
        a, old = c.get_sp(n), c.load(c.get_sp(n), 1 << size)
        v = c.get(s) & (1 << bits) - 1
        new = [lambda: old + v, lambda: old & ~v, lambda: old ^ v, lambda: old | v, lambda: max(signed(old, bits), signed(v, bits)), lambda: min(signed(old, bits), signed(v, bits)),
               lambda: max(old, v), lambda: min(old, v), lambda: v][op]()
        c.store(a, 1 << size, new)
        c.set(t, old)
    return size << 30 | 0x38200000 | order << 22 | s << 16 | op << 12 | n << 5 | t, run


def compare_swap(size, acquire, release, s, n, t):
    def run(c):
        a, m = c.get_sp(n), (1 << (8 << size)) - 1
        old = c.load(a, 1 << size)
        if old == c.get(s) & m: c.store(a, 1 << size, c.get(t))
        c.set(s, old)
    return size << 30 | 0x08A07C00 | acquire << 22 | s << 16 | release << 15 | n << 5 | t, run


def compare_swap_pair(sf, acquire, release, s, n, t):
    def run(c):
        a, bits = c.get_sp(n), width(sf)
        old = c.load(a, bits // 4)
        if old == c.get(s, sf) | c.get(s + 1, sf) << bits: c.store(a, bits // 4, c.get(t, sf) | c.get(t + 1, sf) << bits)
        c.set(s, old & (1 << bits) - 1)
        c.set(s + 1, old >> bits)
    return sf << 30 | 0x08207C00 | acquire << 22 | s << 16 | release << 15 | n << 5 | t, run


def load_exclusive(size, ordered_, n, t):
    def run(c):
        a = c.get_sp(n)
        c.monitor = (a, 1 << size)
        c.set(t, c.load(a, 1 << size))
    return size << 30 | 0x085F7C00 | ordered_ << 15 | n << 5 | t, run


def store_exclusive(size, ordered_, s, n, t):
    def run(c):
        a, held = c.get_sp(n), c.monitor == (c.get_sp(n), 1 << size)
        c.monitor = None
        if held: c.store(a, 1 << size, c.get(t))
        c.set(s, not held)
    return size << 30 | 0x08007C00 | s << 16 | ordered_ << 15 | n << 5 | t, run


def load_exclusive_pair(sf, ordered_, n, t, u):
    def run(c):
        a, half = c.get_sp(n), width(sf) // 8
        c.monitor = (a, 2 * half)
        first, second = c.load(a, half), c.load(a + half, half)
        c.set(t, first)
        c.set(u, second)
    return 1 << 31 | sf << 30 | 0x087F0000 | ordered_ << 15 | u << 10 | n << 5 | t, run


def store_exclusive_pair(sf, ordered_, s, n, t, u):
    def run(c):
        a, half = c.get_sp(n), width(sf) // 8
        held = c.monitor == (a, 2 * half)
        c.monitor = None
        if held: c.store(a, half, c.get(t)); c.store(a + half, half, c.get(u))
        c.set(s, not held)
    return 1 << 31 | sf << 30 | 0x08200000 | s << 16 | ordered_ << 15 | u << 10 | n << 5 | t, run


def clear_exclusive():
    def run(c): c.monitor = None
    return 0xD5033F5F, run
