"""One instruction of a 68000 after another, in Python: the second model that the processor of src/legacy/m68k is compared with (chip_steps.py). Slow, and written to be compared: with the 317,500 cases of
SingleStepTests/m68000, which come out of the chip's own microcode, it agrees in every register, every word of memory, every access and every clock.

An address has a kind: 0 Dn, 1 An, 2 (An), 3 (An)+, 4 -(An), 5 d16(An), 6 d8(An,Xn), 7 xxx.w, 8 xxx.l, 9 d16(PC), 10 d8(PC,Xn), 11 #; from 12 on there is nothing.
"""

C, V, Z, N, X = 1, 2, 4, 8, 16
ALL = X | N | Z | V | C
SUPERVISOR, TRACE = 0x2000, 0x8000
WHOLE = 0xFFFFFFFF
MASK = {1: 0xFF, 2: 0xFFFF, 4: WHOLE}
TOP = {1: 0x80, 2: 0x8000, 4: 0x80000000}

ANY = range(12)
DATA = [0, *range(2, 12)]
ALTERABLE = [0, *range(2, 9)]
MEMORY = range(2, 9)
CONTROL = [2, 5, 6, 7, 8, 9, 10]


def signed(value, size):
    value &= MASK[size]
    return value - 2 * TOP[size] if value & TOP[size] else value


def nz(value, size):
    return (N if value & TOP[size] else 0) | (0 if value & MASK[size] else Z)


class AddressError(Exception):
    def __init__(self, address, read, program):
        super().__init__(address)
        self.address, self.read, self.program = address, read, program


class Chip:
    """d, a (a[7] is the stack pointer in use, `other` the other one), pc, sr. `memory`: words by their addresses; `behind(address)`: what is where nothing was written. `log`: (kind, address, bytes, value) with
    the kinds f, a word of the program; p, an operand that is relative to the program counter; r and w."""

    def __init__(self, behind=lambda address: 0):
        self.d, self.a, self.pc, self.sr, self.other = [0] * 8, [0] * 8, 0, 0x2700, 0
        self.memory, self.behind, self.log = {}, behind, []
        self.clocks, self.stopped = 0, False

    # ---- the bus: 4 clocks for each access

    def word_at(self, address):
        word = self.memory.get(address)
        return self.behind(address) if word is None else word

    def aligned(self, address, read, program=False):
        if address & 1:
            self.clocks += 4
            raise AddressError(address, read, program)

    def read(self, address, size, program=False):
        if size == 4:
            high = self.read(address, 2, program)
            return high << 16 | self.read(address + 2 & WHOLE, 2, program)
        if size == 2:
            self.aligned(address, True, program)
        self.clocks += 4
        address &= 0xFFFFFF
        value = self.word_at(address & ~1)
        if size == 1:
            value = value & 0xFF if address & 1 else value >> 8
        self.log.append(("p" if program else "r", address, size, value))
        return value

    def write(self, address, value, size):
        if size == 4:
            self.write(address, value >> 16, 2)
            return self.write(address + 2 & WHOLE, value, 2)
        if size == 2:
            self.aligned(address, False)
        self.clocks += 4
        address &= 0xFFFFFF
        value &= MASK[size]
        self.log.append(("w", address, size, value))
        if size == 1:
            word = self.word_at(address & ~1)
            value = word & 0xFF00 | value if address & 1 else word & 0xFF | value << 8
        self.memory[address & ~1] = value

    def write_back(self, address, value, size):
        """What was read, or below a register that counts down: the lower half of a long word first."""
        if size == 4:
            self.write(address + 2 & WHOLE, value, 2)
            return self.write(address, value >> 16, 2)
        self.write(address, value, size)

    def program_word(self):
        value = self.word_at(self.pc & 0xFFFFFF)
        self.log.append(("f", self.pc & 0xFFFFFF, 2, value))
        return value

    def fetch(self):
        self.clocks += 4
        value = self.program_word()
        self.pc = self.pc + 2 & WHOLE
        return value

    def immediate(self, size):
        if size == 4:
            high = self.fetch()
            return high << 16 | self.fetch()
        return self.fetch() & MASK[size]

    def jump(self, target, stacked=None):
        """One word more is read than the instruction has. `stacked`: the program counter in the frame when the target is odd."""
        self.clocks += 4
        if target & 1:
            self.stacked = self.start + 2 if stacked is None else stacked
            raise AddressError(target, True, True)
        self.pc = target & WHOLE

    # ---- registers and flags

    def set_sr(self, value):
        value &= 0xA71F
        if (value ^ self.sr) & SUPERVISOR:
            self.a[7], self.other = self.other, self.a[7]
        self.sr = value

    def flags(self, value, which=ALL):
        self.sr = self.sr & ~which | value & which

    def x(self):
        return self.sr >> 4 & 1

    def logic(self, value, size):
        self.flags(nz(value, size), N | Z | V | C)

    def set_d(self, register, value, size):
        self.d[register] = self.d[register] & ~MASK[size] & WHOLE | value & MASK[size]

    def push(self, value):
        self.a[7] = self.a[7] - 4 & WHOLE
        self.write(self.a[7], value, 4)

    def add(self, a, b, size, carry=0, chained=False):
        a, b = a & MASK[size], b & MASK[size]
        total = a + b + carry
        result = total & MASK[size]
        flags = nz(result, size) | (C | X if total > MASK[size] else 0) | (V if ~(a ^ b) & (a ^ result) & TOP[size] else 0)
        self.flags(flags & ~Z | self.sr & Z if chained and result == 0 else flags)
        return result

    def subtract(self, a, b, size, borrow=0, chained=False):
        a, b = a & MASK[size], b & MASK[size]
        total = a - b - borrow
        result = total & MASK[size]
        flags = nz(result, size) | (C | X if total < 0 else 0) | (V if (a ^ b) & (a ^ result) & TOP[size] else 0)
        self.flags(flags & ~Z | self.sr & Z if chained and result == 0 else flags)
        return result

    def compare(self, a, b, size):
        x = self.sr & X
        self.subtract(a, b, size)
        self.flags(x, X)

    def compute(self, what, a, b, size):
        """`a` is the destination. Nothing comes back from a comparison."""
        if what == "add":
            return self.add(a, b, size)
        if what == "sub":
            return self.subtract(a, b, size)
        if what == "cmp":
            return self.compare(a, b, size)
        result = {"or": a | b, "and": a & b, "eor": a ^ b}[what]
        self.logic(result, size)
        return result

    def holds(self, condition):
        c, v, z, n = (bool(self.sr & flag) for flag in (C, V, Z, N))
        rule = [True, not c and not z, not c, not z, not v, not n, n == v, not z and n == v][condition >> 1]
        return rule != bool(condition & 1)

    # ---- effective addresses. `ahead`: from the program counter to the one that an address error stacks

    @staticmethod
    def step(register, size):
        return 2 if size == 1 and register == 7 else size

    def indexed(self, base):
        word = self.fetch()
        index = (self.a if word & 0x8000 else self.d)[word >> 12 & 7]
        self.clocks += 2
        return base + (index if word & 0x800 else signed(index, 2)) + signed(word, 1) & WHOLE

    def address(self, kind, register, size):
        self.program, self.ahead = kind in (9, 10), 0
        if kind == 2:
            return self.a[register]
        if kind == 3:
            at = self.a[register]
            if size == 4:
                self.aligned(at, True)
            self.a[register] = at + self.step(register, size) & WHOLE
            return at
        if kind == 4:
            self.clocks += 2
            self.ahead = 0 if size == 4 else 2
            self.a[register] = self.a[register] - self.step(register, size) & WHOLE
            return self.a[register]
        if kind == 7:
            return signed(self.fetch(), 2) & WHOLE
        if kind == 8:
            return self.immediate(4)
        self.ahead = -2
        base = self.pc if self.program else self.a[register]
        return base + signed(self.fetch(), 2) & WHOLE if kind in (5, 9) else self.indexed(base)

    def source(self, kind, register, size):
        if kind < 2:
            return (self.a if kind else self.d)[register] & MASK[size]
        if kind == 11:
            return self.immediate(size)
        at = self.address(kind, register, size)
        return self.read(at, size, self.program)

    # ---- exceptions

    def exception(self, vector, idle, pc):
        before = self.sr
        self.set_sr(before & ~TRACE | SUPERVISOR)
        self.clocks += idle + 2
        frame = self.a[7] = self.a[7] - 6 & WHOLE
        for offset, value in ((4, pc), (0, before), (2, pc >> 16)):
            self.write(frame + offset, value, 2)
        self.jump(self.read(vector * 4, 4))

    def refuse(self, vector=4):
        self.exception(vector, 4, self.start)

    def for_the_supervisor(self):
        if self.sr & SUPERVISOR:
            return True
        self.refuse(8)
        return False

    def address_error(self, error):
        before = self.sr
        pc = self.pc + self.ahead if self.stacked is None else self.stacked
        tried = self.op & 0xFFE0 | (16 if error.read else 0) | (4 if before & SUPERVISOR else 0) | (2 if error.program else 1)
        self.set_sr(before & ~TRACE | SUPERVISOR)
        self.clocks += 10
        frame = self.a[7] = self.a[7] - 14 & WHOLE
        for offset, value in ((12, pc), (8, before), (10, pc >> 16), (6, self.op), (4, error.address), (0, tried), (2, error.address >> 16)):
            self.write(frame + offset, value, 2)
        self.jump(self.read(12, 4))

    # ---- instructions

    def run_one(self):
        self.start, self.ahead, self.stacked, self.program = self.pc, 2, None, False
        try:
            self.op = self.fetch()
            self.execute(self.op)
        except AddressError as error:
            self.address_error(error)

    def execute(self, op):
        mode, y, x = op >> 3 & 7, op & 7, op >> 9 & 7
        kind = mode if mode < 7 else 7 + y
        size = (1, 2, 4, 0)[op >> 6 & 3]
        line, upper = op >> 12, op & 0x100
        if line == 0:
            if upper and mode == 1:
                return self.movep(op, y, x)
            return self.bits(op, kind, y, x) if upper or x == 4 else self.with_immediate(op, kind, y, x, size)
        if line < 4:
            return self.move(op, kind, y, {1: 1, 3: 2, 2: 4}[line])
        if line == 4:
            return self.line_4(op, kind, mode, y, x, size)
        if line == 5:
            return self.quick(op, kind, y, x, size) if size else self.on_condition(op, kind, y)
        if line == 6:
            return self.branch(op)
        if line == 7:
            if upper:
                return self.refuse()
            self.d[x] = signed(op, 1) & WHOLE
            return self.logic(self.d[x], 4)
        if line in (8, 12):
            if not size:
                return self.product(op, kind, y, x) if line == 12 else self.quotient(op, kind, y, x)
            if op & 0x1F0 == 0x100:
                return self.decimal(op, y, x, self.add_decimal if line == 12 else self.subtract_decimal)
            if line == 12 and op & 0x130 == 0x100:
                return self.exchange(op, y, x)
            return self.binary(op, kind, y, x, size, "and" if line == 12 else "or")
        if line in (9, 11, 13):
            what = {9: "sub", 11: "cmp", 13: "add"}[line]
            if not size:
                return self.to_address(op, kind, y, x, what)
            if line == 11 and upper:
                return self.compare_memory(y, x, size) if mode == 1 else self.binary(op, kind, y, x, size, "eor")
            if op & 0x130 == 0x100:
                return self.chained(op, y, x, size, self.add if line == 13 else self.subtract)
            return self.binary(op, kind, y, x, size, what)
        if line == 14:
            return self.shifts(op, kind, y, x, size)
        self.refuse(10 if line == 10 else 11)

    def change(self, kind, register, size, function, idle_long, idle=0):
        """Read, compute, write back, in a data register or in memory. No result: nothing is written."""
        if kind == 0:
            result = function(self.d[register] & MASK[size])
            if result is not None:
                self.set_d(register, result, size)
            self.clocks += idle_long if size == 4 else idle
            return
        at = self.address(kind, register, size)
        result = function(self.read(at, size))
        if result is not None:
            self.write_back(at, result, size)

    def with_immediate(self, op, kind, y, x, size):
        what = ("or", "and", "sub", "add", None, "eor", "cmp", None)[x]
        if what is None or not size:
            return self.refuse()
        if kind == 11 and what in ("or", "and", "eor") and size != 4:
            if size == 2 and not self.for_the_supervisor():
                return None
            value = self.fetch() | (0xFF00 if size == 1 and what == "and" else 0)
            if size == 1 and what != "and":
                value &= 0xFF
            self.clocks += 12
            return self.set_sr({"or": self.sr | value, "and": self.sr & value, "eor": self.sr ^ value}[what])
        if kind not in ALTERABLE:
            return self.refuse()
        value = self.immediate(size)
        self.change(kind, y, size, lambda a: self.compute(what, a, value, size), 2 if what == "cmp" else 4)

    def bits(self, op, kind, y, x):
        what, by_register = op >> 6 & 3, op & 0x100
        if kind not in (ALTERABLE if what else DATA) or (kind == 11 and not by_register):
            return self.refuse()
        number = self.d[x] if by_register else self.fetch()
        number &= 7 if kind else 31
        if kind == 0:
            value = self.d[y]
            self.clocks += (2 if number < 16 else 4) + (2 if what == 2 else 0) if what else 2
        elif kind == 11:
            value = self.immediate(1)
            self.clocks += 2
        else:
            at = self.address(kind, y, 1)
            value = self.read(at, 1, self.program)
        one = 1 << number
        self.flags(0 if value & one else Z, Z)
        if not what:
            return None
        value = {1: value ^ one, 2: value & ~one, 3: value | one}[what]
        if kind:
            return self.write(at, value, 1)
        self.d[y] = value

    def movep(self, op, y, x):
        at = self.a[y] + signed(self.fetch(), 2) & WHOLE
        count = 4 if op & 0x40 else 2
        if op & 0x80:
            for i in range(count):
                self.write(at + 2 * i & WHOLE, self.d[x] >> 8 * (count - 1 - i), 1)
            return
        value = 0
        for i in range(count):
            value = value << 8 | self.read(at + 2 * i & WHOLE, 1)
        self.set_d(x, value, count)

    def move(self, op, kind, y, size):
        register, mode = op >> 9 & 7, op >> 6 & 7
        to = mode if mode < 7 else 7 + register
        if kind > 11 or (size == 1 and 1 in (kind, to)) or to not in (1, *ALTERABLE):
            return self.refuse()
        value = self.source(kind, y, size)
        if to == 1:
            self.a[register] = signed(value, size) & WHOLE
            return None
        before = self.sr
        self.logic(value, size)
        if to == 0:
            return self.set_d(register, value, size)
        in_memory = 2 <= kind < 11
        if to == 3:
            at = self.a[register]
        elif to == 4:
            at = self.a[register] - self.step(register, size) & WHOLE
            if size != 4:
                self.a[register] = at
        else:
            at = self.address(to, register, size)
        self.ahead = 2 if to < 5 else 0
        if size != 1 and at & 1:                    # how far things are when the write fails
            if to == 4:
                self.clocks += 4
                if size == 2:
                    self.op = self.program_word()
            if to == 8 and in_memory:
                self.clocks -= 4
                self.ahead = -2
            if size == 4 and in_memory and to in (2, 3, 8):
                self.logic(value, 2)
            elif size == 4 and not in_memory and to in (2, 3):
                self.sr = before
            elif size == 4 and not in_memory and to in (5, 6):
                self.sr = before & ~(N | Z) | self.sr & N
        (self.write_back if to == 4 else self.write)(at, value, size)
        if to == 3:
            self.a[register] = at + self.step(register, size) & WHOLE
        if to == 4:
            self.a[register] = at

    def line_4(self, op, kind, mode, y, x, size):
        if op & 0x100:
            if size == 4:
                return self.check(kind, y, x)
            if size or kind not in CONTROL:
                return self.refuse()
            at = self.address(kind, y, 4)           # lea
            self.clocks += 2 if kind in (6, 10) else 0
            self.a[x] = at
            return None
        if x == 0 and not size:                     # move sr,<ea>
            if kind not in ALTERABLE:
                return self.refuse()
            if kind == 0:
                self.clocks += 2
                return self.set_d(y, self.sr, 2)
            at = self.address(kind, y, 2)
            self.read(at, 2)
            return self.write(at, self.sr, 2)
        if x in (2, 3) and not size:                # move <ea>,ccr and sr
            if kind not in DATA:
                return self.refuse()
            if x == 3 and not self.for_the_supervisor():
                return None
            value = self.source(kind, y, 2)
            self.clocks += 8
            return self.set_sr(value if x == 3 else self.sr & 0xFF00 | value & 0xFF)
        if x < 4:
            if not size or kind not in ALTERABLE:
                return self.refuse()
            functions = (lambda a: self.subtract(0, a, size, self.x(), True), lambda a: self.logic(0, size) or 0, lambda a: self.subtract(0, a, size), lambda a: self.compute("eor", a, MASK[size], size))
            return self.change(kind, y, size, functions[x], 2)
        if x == 4:
            if size == 1:
                return self.change(kind, y, 1, lambda a: self.subtract_decimal(0, a), 0, 2) if kind in ALTERABLE else self.refuse()
            if size == 2 and mode:                  # pea
                if kind not in CONTROL:
                    return self.refuse()
                at = self.address(kind, y, 4)
                self.clocks += 2 if kind in (6, 10) else 0
                return self.push(at)
            if mode:
                return self.movem_store(op, kind, y)
            if size == 2:                           # swap
                self.d[y] = self.d[y] >> 16 | self.d[y] << 16 & WHOLE
                return self.logic(self.d[y], 4)
            wide = 2 if size == 4 else 4            # ext
            self.set_d(y, signed(self.d[y], wide // 2), wide)
            return self.logic(self.d[y], wide)
        if x == 5:
            if op == 0x4AFC or kind not in ALTERABLE:
                return self.refuse()
            if size:                                # tst
                return self.logic(self.source(kind, y, size), size)
            if kind == 0:                           # tas
                self.logic(self.d[y], 1)
                self.d[y] |= 0x80
                return None
            at = self.address(kind, y, 1)
            value = self.read(at, 1)
            self.logic(value, 1)
            self.clocks += 2
            return self.write(at, value | 0x80, 1)
        if x == 6:
            return self.movem_load(op, kind, y) if size in (0, 4) else self.refuse()
        if size in (0, 4):                          # jmp, jsr
            if kind not in CONTROL:
                return self.refuse()
            target, back = self.address(kind, y, 4), self.pc
            self.clocks += {2: 0, 5: -2, 7: -2, 9: -2, 8: -4, 6: 0, 10: 0}[kind]
            self.jump(target, None if size == 0 else back)
            return self.push(back) if size else None
        return self.line_4e(op, mode, y) if size == 2 else self.refuse()

    def line_4e(self, op, mode, y):
        if mode < 2:
            return self.exception(32 + (op & 15), 4, self.pc)
        if mode == 2:                               # link
            room = signed(self.fetch(), 2)
            self.push(self.a[y])
            self.a[y] = self.a[7]
            self.a[7] = self.a[7] + room & WHOLE
            return None
        if mode == 3:                               # unlk
            at = self.a[y]
            value = self.read(at, 4)
            self.a[7] = at + 4 & WHOLE
            self.a[y] = value
            return None
        if mode == 7 or (mode == 6 and y == 4):
            return self.refuse()
        if (mode < 6 or y in (0, 2, 3)) and not self.for_the_supervisor():
            return None
        if mode == 4:
            self.other = self.a[y]
        elif mode == 5:
            self.a[y] = self.other
        elif y == 0:                                # reset
            self.clocks += 128
        elif y == 2:
            self.set_sr(self.fetch())
            self.clocks -= 4
            self.stopped = True
        elif y == 5:                                # rts
            target = self.read(self.a[7], 4)
            self.a[7] = self.a[7] + 4 & WHOLE
            self.jump(target)
        elif y in (3, 7):                           # rte, rtr
            status = self.read(self.a[7], 2)
            target = self.read(self.a[7] + 2 & WHOLE, 4)
            self.a[7] = self.a[7] + 6 & WHOLE
            self.set_sr(status if y == 3 else self.sr & 0xFF00 | status & 0xFF)
            self.jump(target)
        elif y == 6 and self.sr & V:                # trapv
            self.exception(7, 4, self.pc)

    def movem_store(self, op, kind, y):
        if kind not in (2, 4, 5, 6, 7, 8):
            return self.refuse()
        size = 4 if op & 0x40 else 2
        chosen = self.fetch()
        registers = self.d + self.a
        if kind == 4:
            at = self.a[y]
            for i in range(16):
                if chosen >> i & 1:
                    at = at - size & WHOLE
                    self.write_back(at, registers[15 - i], size)
            self.a[y] = at
            return None
        at = self.address(kind, y, size)
        self.ahead = 2
        for i in range(16):
            if chosen >> i & 1:
                self.write(at, registers[i], size)
                at = at + size & WHOLE

    def movem_load(self, op, kind, y):
        if kind not in (3, *CONTROL):
            return self.refuse()
        size = 4 if op & 0x40 else 2
        chosen = self.fetch()
        at = self.a[y] if kind == 3 else self.address(kind, y, size)
        self.ahead = 2
        for i in range(16):
            if chosen >> i & 1:
                (self.d if i < 8 else self.a)[i & 7] = signed(self.read(at, size, self.program), size) & WHOLE
                at = at + size & WHOLE
        self.read(at, 2, self.program)
        if kind == 3:
            self.a[y] = at

    def check(self, kind, y, x):
        if kind not in DATA:
            return self.refuse()
        bound, value = signed(self.source(kind, y, 2), 2), signed(self.d[x], 2)
        self.logic(value, 2)
        if 0 <= value <= bound:
            self.clocks += 6
        else:
            self.exception(6, 8 if value > bound or bound - value > 0x7FFF else 10, self.pc)

    def quick(self, op, kind, y, x, size):
        number, what = x or 8, "sub" if op & 0x100 else "add"
        if kind == 1 and size != 1:
            self.a[y] = self.a[y] + (number if what == "add" else -number) & WHOLE
            self.clocks += 4
            return None
        if kind not in ALTERABLE:
            return self.refuse()
        self.change(kind, y, size, lambda a: self.compute(what, a, number, size), 4)

    def on_condition(self, op, kind, y):
        holds = self.holds(op >> 8 & 15)
        if kind == 1:                               # dbcc
            target = self.pc + signed(self.fetch(), 2) & WHOLE
            left = self.d[y] - 1 & 0xFFFF
            if holds:
                self.clocks += 4
            elif left == 0xFFFF:
                self.clocks += 6
                self.set_d(y, left, 2)
            else:
                self.clocks -= 2
                self.jump(target, self.start + 4)
                self.set_d(y, left, 2)
            return None
        if kind not in ALTERABLE:
            return self.refuse()
        value = 0xFF if holds else 0
        self.change(kind, y, 1, lambda a: value, 0, 2 if holds else 0)

    def branch(self, op):
        condition, base = op >> 8 & 15, self.pc
        displacement = signed(op, 1)
        word = displacement == 0
        if word:
            displacement = signed(self.fetch(), 2)
        target = base + displacement & WHOLE
        if condition != 1 and not self.holds(condition):
            self.clocks += 4
            return
        self.clocks += -2 if word else 2
        if condition == 1:
            self.push(self.pc)
        self.jump(target, target if condition == 1 else None)

    def binary(self, op, kind, y, x, size, what):
        if not op & 0x100:
            if kind not in (DATA if what in ("or", "and") else ANY) or (kind == 1 and size == 1):
                return self.refuse()
            value = self.source(kind, y, size)
            result = self.compute(what, self.d[x] & MASK[size], value, size)
            if result is not None:
                self.set_d(x, result, size)
            if size == 4:
                self.clocks += 4 if result is not None and kind in (0, 1, 11) else 2
            return None
        if kind not in (ALTERABLE if what == "eor" else MEMORY):
            return self.refuse()
        self.change(kind, y, size, lambda a: self.compute(what, a, self.d[x] & MASK[size], size), 4)

    def to_address(self, op, kind, y, x, what):
        size = 4 if op & 0x100 else 2
        if kind > 11:
            return self.refuse()
        value = signed(self.source(kind, y, size), size)
        if what == "cmp":
            self.clocks += 2
            return self.compare(self.a[x], value, 4)
        self.a[x] = self.a[x] + (value if what == "add" else -value) & WHOLE
        self.clocks += 4 if size == 2 or kind in (0, 1, 11) else 2

    def before(self, register, size):
        at = self.a[register] - self.step(register, size) & WHOLE
        if size == 4:
            low = self.read(at + 2 & WHOLE, 2)
            self.a[register] = at
            return self.read(at, 2) << 16 | low
        self.a[register] = at
        return self.read(at, size)

    def chained(self, op, y, x, size, function):
        if op & 8:
            self.clocks += 2
            b = self.before(y, size)
            a = self.before(x, size)
            return self.write_back(self.a[x], function(a, b, size, self.x(), True), size)
        self.set_d(x, function(self.d[x], self.d[y], size, self.x(), True), size)
        self.clocks += 4 if size == 4 else 0

    def compare_memory(self, y, x, size):
        at = self.a[y]
        self.a[y] = at + min(self.step(y, size), 2) & WHOLE
        b = self.read(at, size)
        self.a[y] = at + self.step(y, size) & WHOLE
        a = self.read(self.a[x], size)
        self.a[x] = self.a[x] + self.step(x, size) & WHOLE
        self.compare(a, b, size)

    def add_decimal(self, a, b):
        total = a + b + self.x()
        result = total + (6 if (a & 15) + (b & 15) + self.x() > 9 else 0) + (0x60 if total > 0x99 else 0) & 0xFF
        self.flags((C | X if total > 0x99 else 0) | (N if result & 0x80 else 0) | (V if ~total & result & 0x80 else 0) | (0 if result else self.sr & Z))
        return result

    def subtract_decimal(self, a, b):
        total = a - b - self.x()
        corrected = total - (6 if (a & 15) - (b & 15) - self.x() < 0 else 0) - (0x60 if total < 0 else 0)
        result = corrected & 0xFF
        self.flags((C | X if corrected < 0 else 0) | (N if result & 0x80 else 0) | (V if total & ~result & 0x80 else 0) | (0 if result else self.sr & Z))
        return result

    def decimal(self, op, y, x, function):
        self.clocks += 2
        if op & 8:
            b = self.before(y, 1)
            a = self.before(x, 1)
            return self.write(self.a[x], function(a, b), 1)
        self.set_d(x, function(self.d[x] & 0xFF, self.d[y] & 0xFF), 1)

    def exchange(self, op, y, x):
        left, right = {8: (self.d, self.d), 9: (self.a, self.a), 17: (self.d, self.a)}.get(op >> 3 & 31, (None, None))
        if left is None:
            return self.refuse()
        left[x], right[y] = right[y], left[x]
        self.clocks += 2

    def product(self, op, kind, y, x):
        if kind not in DATA:
            return self.refuse()
        factor = self.source(kind, y, 2)
        if op & 0x100:
            self.d[x] = signed(factor, 2) * signed(self.d[x], 2) & WHOLE
            additions = bin((factor ^ factor << 1) & 0xFFFF).count("1")
        else:
            self.d[x] = factor * (self.d[x] & 0xFFFF)
            additions = bin(factor).count("1")
        self.logic(self.d[x], 4)
        self.clocks += 34 + 2 * additions

    def quotient(self, op, kind, y, x):
        if kind not in DATA:
            return self.refuse()
        divisor, dividend = self.source(kind, y, 2), self.d[x]
        too_large = N | V
        if divisor == 0:
            self.flags(0, N | Z | V | C)
            return self.exception(5, 8, self.pc)
        if not op & 0x100:
            if dividend >> 16 >= divisor:
                self.clocks += 6
                return self.flags(too_large, N | Z | V | C)
            self.clocks += 72 + self.steps_of_divu(dividend, divisor << 16)
            self.d[x] = dividend % divisor << 16 | dividend // divisor
            return self.logic(dividend // divisor, 2)
        a, b = signed(dividend, 4), signed(divisor, 2)
        self.clocks += 10 if a < 0 else 8
        if abs(a) >> 16 >= abs(b):
            self.clocks += 4
            return self.flags(too_large, N | Z | V | C)
        quotient, rest = divmod(abs(a), abs(b))
        self.clocks += 110 + (0 if b < 0 else 2 if a < 0 else -2) + 2 * bin(~quotient & 0xFFFE).count("1")
        if (a < 0) != (b < 0):
            quotient = -quotient
        if not -0x8000 <= quotient <= 0x7FFF:
            return self.flags(too_large, N | Z | V | C)
        self.d[x] = ((-rest if a < 0 else rest) & 0xFFFF) << 16 | quotient & 0xFFFF
        self.logic(quotient, 2)

    @staticmethod
    def steps_of_divu(rest, place):
        clocks = 0
        for _ in range(15):
            rest *= 2
            if rest > WHOLE:
                rest = rest - place & WHOLE
            else:
                clocks += 2 if rest >= place else 4
                rest -= place if rest >= place else 0
        return clocks

    def shifts(self, op, kind, y, x, size):
        left = op & 0x100
        if not size:
            if x > 3 or kind not in MEMORY:
                return self.refuse()
            return self.change(kind, y, 2, lambda a: self.shifted(x, left, a, 2, 1), 0)
        count = self.d[x] & 63 if op & 0x20 else x or 8
        self.set_d(y, self.shifted(op >> 3 & 3, left, self.d[y] & MASK[size], size, count), size)
        self.clocks += (4 if size == 4 else 2) + 2 * count

    def shifted(self, what, left, value, size, count):
        """0 arithmetic, 1 logical, 2 through X, 3 around."""
        top, x, changed = TOP[size], self.x(), False
        out = x if what == 2 else 0
        for _ in range(count):
            out = int(bool(value & (top if left else 1)))
            into = (int(bool(value & top)) if not left else 0, 0, x, out)[what]
            moved = value << 1 & MASK[size] | into if left else value >> 1 | (top if into else 0)
            changed = changed or bool((moved ^ value) & top)
            value = moved
            x = x if what == 3 else out
        self.flags(nz(value, size) | (C if out else 0) | (X if x else 0) | (V if what == 0 and left and changed else 0))
        return value
