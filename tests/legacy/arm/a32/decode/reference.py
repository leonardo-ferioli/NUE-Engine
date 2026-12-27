# A second decoder of the ARMv4T and the ARMv5TE, written from the encoding tables of the architecture as a tree over the bits, and not from NUE's tables of patterns. What it
# says is what the tests hold against src/legacy/arm/a32/decode: this file and that code share nothing.
#
#   python -I reference.py                   writes thumb.inc, arm_space.inc and arm_words.inc next to it (the texts of the words, and checksums where there are too many)
#   python -I reference.py thumb 4400        the 64 halfwords from 4400 on, as thumb.inc sums them up, for both processors
#   python -I reference.py space 01          the 512 words of bits 27 to 20 = 01, as arm_space.inc does
#   python -I reference.py arm E8BD8010 ...  single words
#
# The text of what is not an instruction is "-". Differences from llvm-objdump and Capstone: compare.py, and README.md of the decoder's folder.
import pathlib
import random
import sys
import zlib

V4T, V5TE = 4, 5
R = ["r%d" % n for n in range(13)] + ["sp", "lr", "pc"]
CONDITIONS = ["eq", "ne", "cs", "cc", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", ""]
SHIFTS = ["lsl", "lsr", "asr", "ror"]
MASK = 0xFFFFFFFF


class Undefined(Exception):
    pass


def need(condition):
    if not condition:
        raise Undefined


def bits(w, high, low):
    return w >> low & ((1 << (high - low + 1)) - 1)


def signed(v, width):
    return v - (1 << width) if v >> (width - 1) else v


def number(v, sign=""):
    return "#" + sign + (str(v) if v < 10 else "0x%X" % v)


def address(v):
    return "0x%08X" % (v & MASK)


def registers(mask):
    out, n = [], 0
    while n < 16:
        if mask >> n & 1:
            end = n
            while end + 1 <= 12 and mask >> (end + 1) & 1:
                end += 1
            out += [R[n] + "-" + R[end]] if end - n >= 2 else [R[k] for k in range(n, end + 1)]
            n = end
        n += 1
    return "{" + ", ".join(out) + "}"


def immediate_shift(kind, amount):          # as an operand is written behind its register
    if kind == 3 and amount == 0:
        return ", rrx"
    if kind == 0 and amount == 0:
        return ""
    return ", %s #%d" % (SHIFTS[kind], amount or 32)


def place(base, offset, pre, up, back):     # offset: text without its sign
    sign = "" if up else "-"
    if offset is None:
        return "[%s]" % base
    offset = offset.replace("#", "#" + sign, 1) if offset.startswith("#") else sign + offset
    return "[%s, %s]%s" % (base, offset, "!" if back else "") if pre else "[%s], %s" % (base, offset)


# ---------------------------------------------------------------- ARM state

def data_processing(w, c, pc):
    names = ["and", "eor", "sub", "rsb", "add", "adc", "sbc", "rsc", "tst", "teq", "cmp", "cmn", "orr", "mov", "bic", "mvn"]
    op, s, rn, rd = bits(w, 24, 21), bits(w, 20, 20), bits(w, 19, 16), bits(w, 15, 12)
    name, note = names[op], ""
    by_register = not bits(w, 25, 25) and bits(w, 4, 4)
    if bits(w, 25, 25):
        turn = 2 * bits(w, 11, 8)
        value = (bits(w, 7, 0) >> turn | bits(w, 7, 0) << (32 - turn)) & MASK
        second = number(value)
        if rn == 15 and not s and op in (2, 4):
            note = " ; " + address(pc + 8 + (value if op == 4 else -value))
    elif by_register:
        need(bits(w, 11, 8) != 15)
        second = "%s, %s %s" % (R[w & 15], SHIFTS[bits(w, 6, 5)], R[bits(w, 11, 8)])
    else:
        second = R[w & 15] + immediate_shift(bits(w, 6, 5), bits(w, 11, 7))
    if op in (8, 9, 10, 11):
        need(rd == 0)
        return "%s%s %s, %s" % (name, c, R[rn], second)
    if op in (13, 15):
        need(rn == 0)
        if op == 13 and "," in second:      # mov with a shift has the shift's name
            value, shift = second.split(", ")
            kind, _, amount = shift.partition(" ")
            return "%s%s%s %s, %s%s" % (kind, "s" if s else "", c, R[rd], value, ", " + amount if amount else "")
        return "%s%s%s %s, %s" % (name, "s" if s else "", c, R[rd], second)
    return "%s%s%s %s, %s, %s%s" % (name, "s" if s else "", c, R[rd], R[rn], second, note)


def multiply(w, c):                         # bits 7 to 4 are 1001 and bits 27 to 24 are 0
    kind, s, high, low, rs, rm = bits(w, 23, 21), "s" if bits(w, 20, 20) else "", bits(w, 19, 16), bits(w, 15, 12), bits(w, 11, 8), w & 15
    need(15 not in (high, rs, rm))
    if kind == 0:
        need(low == 0)
        return "mul%s%s %s, %s, %s" % (s, c, R[high], R[rm], R[rs])
    need(low != 15)
    if kind == 1:
        return "mla%s%s %s, %s, %s, %s" % (s, c, R[high], R[rm], R[rs], R[low])
    need(kind >= 4 and high != low)
    return "%s%s%s %s, %s, %s, %s" % (("umull", "umlal", "smull", "smlal")[kind - 4], s, c, R[low], R[high], R[rm], R[rs])


def swap(w, c):
    need(bits(w, 27, 23) == 2 and bits(w, 21, 20) == 0 and bits(w, 11, 8) == 0)
    rn, rd, rm = bits(w, 19, 16), bits(w, 15, 12), w & 15
    need(15 not in (rn, rd, rm))
    return "swp%s%s %s, %s, [%s]" % ("b" if bits(w, 22, 22) else "", c, R[rd], R[rm], R[rn])


def extra_transfer(w, c, pc, arch):         # halfwords, signed bytes, pairs
    p, u, by_value, back, load, kind = bits(w, 24, 24), bits(w, 23, 23), bits(w, 22, 22), bits(w, 21, 21), bits(w, 20, 20), bits(w, 6, 5)
    rn, rd, rm = bits(w, 19, 16), bits(w, 15, 12), w & 15
    pair = not load and kind >= 2
    name = ("ldrh", "ldrsb", "ldrsh")[kind - 1] if load else ("strh", "ldrd", "strd")[kind - 1]
    need(p or not back)
    if pair:
        need(arch >= V5TE and rd % 2 == 0 and rd != 14)
    need(rd != 15 and not ((back or not p) and rn == 15))
    note = ""
    if by_value:
        value = bits(w, 11, 8) << 4 | rm
        offset = number(value) if value or not u or back or not p else None
        if rn == 15 and name != "strh" and name != "strd":
            note = " ; " + address(pc + 8 + (value if u else -value))
    else:
        need(bits(w, 11, 8) == 0 and rm != 15)
        offset = R[rm]
    return "%s%s %s, %s%s" % (name, c, R[rd] + (", " + R[rd + 1] if pair else ""), place(R[rn], offset, p, u, back), note)


def miscellaneous(w, c, arch):              # the compares without S
    op, low, rm = bits(w, 22, 21), bits(w, 7, 4), w & 15
    state = "spsr" if op & 2 else "cpsr"
    if low == 0 and not op & 1:
        need(bits(w, 19, 16) == 15 and bits(w, 11, 0) == 0 and bits(w, 15, 12) != 15)
        return "mrs%s %s, %s" % (c, R[bits(w, 15, 12)], state)
    if low == 0:
        need(bits(w, 15, 8) == 0xF0 and rm != 15 and bits(w, 19, 16))
        return "msr%s %s_%s, %s" % (c, state, fields(w), R[rm])
    if low == 1 and op == 1:
        need(bits(w, 19, 8) == 0xFFF)
        return "bx%s %s" % (c, R[rm])
    need(arch >= V5TE)
    if low == 1 and op == 3:
        need(bits(w, 19, 16) == 15 and bits(w, 11, 8) == 15 and bits(w, 15, 12) != 15 and rm != 15)
        return "clz%s %s, %s" % (c, R[bits(w, 15, 12)], R[rm])
    if low == 3 and op == 1:
        need(bits(w, 19, 8) == 0xFFF and rm != 15)
        return "blx%s %s" % (c, R[rm])
    if low == 5:
        rn, rd = bits(w, 19, 16), bits(w, 15, 12)
        need(bits(w, 11, 8) == 0 and 15 not in (rn, rd, rm))
        return "%s%s %s, %s, %s" % (("qadd", "qsub", "qdadd", "qdsub")[op], c, R[rd], R[rm], R[rn])
    if low == 7 and op == 1:
        need(c == "")
        return "bkpt " + number(bits(w, 19, 8) << 4 | rm)
    need(low & 9 == 8)
    high, acc, rs, x, y = bits(w, 19, 16), bits(w, 15, 12), bits(w, 11, 8), "bt"[bits(w, 5, 5)], "bt"[bits(w, 6, 6)]
    need(15 not in (high, acc, rs, rm))
    if op == 0:
        return "smla%s%s%s %s, %s, %s, %s" % (x, y, c, R[high], R[rm], R[rs], R[acc])
    if op == 1 and x == "b":
        return "smlaw%s%s %s, %s, %s, %s" % (y, c, R[high], R[rm], R[rs], R[acc])
    if op == 2:
        need(high != acc)
        return "smlal%s%s%s %s, %s, %s, %s" % (x, y, c, R[acc], R[high], R[rm], R[rs])
    need(acc == 0)
    return "smul%s%s%s %s, %s, %s" % ("w" if op == 1 else x, y, c, R[high], R[rm], R[rs])


def fields(w):
    return "".join(letter for letter, bit in (("f", 19), ("s", 18), ("x", 17), ("c", 16)) if w >> bit & 1)


def single_transfer(w, c, pc, arch):
    by_register, p, u, byte, t, load = bits(w, 25, 25), bits(w, 24, 24), bits(w, 23, 23), bits(w, 22, 22), bits(w, 21, 21), bits(w, 20, 20)
    rn, rd, rm = bits(w, 19, 16), bits(w, 15, 12), w & 15
    back, user = t or not p, t and not p
    need(not (back and rn == 15) and not (rd == 15 and (byte or user)))
    note = ""
    if by_register:
        need(not bits(w, 4, 4) and rm != 15)
        offset = R[rm] + immediate_shift(bits(w, 6, 5), bits(w, 11, 7))
    else:
        value = w & 0xFFF
        offset = number(value) if value or not u or back else None
        if rn == 15 and load:
            note = " ; " + address(pc + 8 + (value if u else -value))
    name = ("ldr" if load else "str") + ("b" if byte else "") + ("t" if user else "")
    return "%s%s %s, %s%s" % (name, c, R[rd], place(R[rn], offset, p, u, back), note)


def block_transfer(w, c):
    p, u, user, back, load, rn, mask = bits(w, 24, 24), bits(w, 23, 23), bits(w, 22, 22), bits(w, 21, 21), bits(w, 20, 20), bits(w, 19, 16), w & 0xFFFF
    need(mask and rn != 15)
    if rn == 13 and back and not user and bin(mask).count("1") > 1:
        if load and not p and u:
            return "pop%s %s" % (c, registers(mask))
        if not load and p and not u:
            return "push%s %s" % (c, registers(mask))
    return "%s%s%s %s%s, %s%s" % ("ldm" if load else "stm", ("da", "", "db", "ib")[p * 2 + u], c, R[rn], "!" if back else "", registers(mask), "^" if user else "")


def coprocessor(w, c, pc, arch):
    cp = bits(w, 11, 8)
    need(arch >= V5TE and cp >= 14)
    crn, crd, crm = bits(w, 19, 16), bits(w, 15, 12), w & 15
    if bits(w, 27, 24) == 14:
        if not bits(w, 4, 4):
            return "cdp%s p%d, %d, c%d, c%d, c%d, %d" % (c, cp, bits(w, 23, 20), crd, crn, crm, bits(w, 7, 5))
        load = bits(w, 20, 20)
        need(load or crd != 15)
        return "%s%s p%d, %d, %s, c%d, c%d, %d" % ("mrc" if load else "mcr", c, cp, bits(w, 23, 21), "apsr_nzcv" if crd == 15 else R[crd], crn, crm, bits(w, 7, 5))
    p, u, long_, back, load = bits(w, 24, 24), bits(w, 23, 23), bits(w, 22, 22), bits(w, 21, 21), bits(w, 20, 20)
    if not p and not u and not back:
        need(long_ and crn != 15 and crd != 15 and not (load and crn == crd))
        return "%s%s p%d, %d, %s, %s, c%d" % ("mrrc" if load else "mcrr", c, cp, bits(w, 7, 4), R[crd], R[crn], crm)
    need(not (back and crn == 15))
    value, note = w & 0xFF, ""
    if not p and not back:
        where = "[%s], {%d}" % (R[crn], value)
    else:
        where = place(R[crn], number(4 * value) if value or not u or back else None, p, u, back)
        if crn == 15 and load:
            note = " ; " + address(pc + 8 + 4 * (value if u else -value))
    return "%s%s%s p%d, c%d, %s%s" % ("ldc" if load else "stc", "l" if long_ else "", c, cp, crd, where, note)


def unconditional(w, pc, arch):
    need(arch >= V5TE)
    if bits(w, 27, 25) == 5:
        return "blx " + address(pc + 8 + 4 * signed(w & 0xFFFFFF, 24) + 2 * bits(w, 24, 24))
    need(bits(w, 27, 26) == 1 and bits(w, 24, 24) and bits(w, 22, 20) == 5 and bits(w, 15, 12) == 15)
    rn, u, note = bits(w, 19, 16), bits(w, 23, 23), ""
    if bits(w, 25, 25):
        need(not bits(w, 4, 4) and w & 15 != 15)
        offset = R[w & 15] + immediate_shift(bits(w, 6, 5), bits(w, 11, 7))
    else:
        value = w & 0xFFF
        offset = number(value) if value or not u else None
        if rn == 15:
            note = " ; " + address(pc + 8 + (value if u else -value))
    return "pld %s%s" % (place(R[rn], offset, 1, u, 0), note)


def arm(w, pc, arch):
    try:
        if w >> 28 == 15:
            return unconditional(w, pc, arch)
        c, group = CONDITIONS[w >> 28], bits(w, 27, 25)
        if group == 0 and bits(w, 7, 7) and bits(w, 4, 4):
            if bits(w, 6, 5):
                return extra_transfer(w, c, pc, arch)
            return swap(w, c) if bits(w, 24, 24) else multiply(w, c)
        if group in (0, 1) and bits(w, 24, 23) == 2 and not bits(w, 20, 20):
            if group == 0:
                return miscellaneous(w, c, arch)
            need(bits(w, 21, 21) and bits(w, 15, 12) == 15)
            if not bits(w, 22, 22) and not bits(w, 19, 16):
                return "nop" + c            # msr of no field
            need(bits(w, 19, 16))
            turn = 2 * bits(w, 11, 8)
            return "msr%s %s_%s, %s" % (c, "spsr" if bits(w, 22, 22) else "cpsr", fields(w), number((bits(w, 7, 0) >> turn | bits(w, 7, 0) << (32 - turn)) & MASK))
        if group in (0, 1):
            return data_processing(w, c, pc)
        if group in (2, 3):
            return single_transfer(w, c, pc, arch)
        if group == 4:
            return block_transfer(w, c)
        if group == 5:
            return "%s%s %s" % ("bl" if bits(w, 24, 24) else "b", c, address(pc + 8 + 4 * signed(w & 0xFFFFFF, 24)))
        if bits(w, 27, 24) == 15:
            return "svc%s %s" % (c, number(w & 0xFFFFFF))
        return coprocessor(w, c, pc, arch)
    except Undefined:
        return "-"


# ---------------------------------------------------------------- Thumb state

def thumb(h, second, pc, arch):
    try:
        return thumb_tree(h, second, pc, arch)
    except Undefined:
        return "-"


def thumb_tree(h, second, pc, arch):
    a, b, c, imm8, high = R[h & 7], R[h >> 3 & 7], R[h >> 6 & 7], h & 0xFF, R[h >> 8 & 7]
    imm5, five = h >> 6 & 31, h >> 11
    if five < 3:                                                        # 1: a shift by a number
        if five == 0 and imm5 == 0:
            return "movs %s, %s" % (a, b)
        return "%ss %s, %s, #%d" % (SHIFTS[five], a, b, imm5 or 32)
    if five == 3:                                                       # 2
        return "%s %s, %s, %s" % ("subs" if h >> 9 & 1 else "adds", a, b, number(h >> 6 & 7) if h >> 10 & 1 else c)
    if five < 8:                                                        # 3
        return ("movs {0}, {1}", "cmp {0}, {1}", "adds {0}, {1}", "subs {0}, {1}")[five - 4].format(high, number(imm8))
    if five == 8 and not h >> 10 & 1:                                   # 4
        name = ("ands", "eors", "lsls", "lsrs", "asrs", "adcs", "sbcs", "rors", "tst", "rsbs", "cmp", "cmn", "orrs", "muls", "bics", "mvns")[h >> 6 & 15]
        return "%s %s, %s%s" % (name, a, b, ", #0" if name == "rsbs" else ", " + a if name == "muls" else "")
    if five == 8:                                                       # 5: every register
        kind, d, m = h >> 8 & 3, (h & 7) | (h >> 4 & 8), h >> 3 & 15
        if kind == 0:
            need(d != 15 or m != 15)
            return "add %s, %s" % (R[d], R[m])
        if kind == 1:
            need(d != 15)
            return "cmp %s, %s" % (R[d], R[m])
        if kind == 2:
            return "mov %s, %s" % (R[d], R[m])
        need(h & 7 == 0)
        if h >> 7 & 1:
            need(arch >= V5TE and m != 15)
            return "blx " + R[m]
        need(m != 15 or pc % 4 == 0)
        return "bx " + R[m]
    if five == 9:                                                       # 6: a literal
        return "ldr %s, %s ; %s" % (high, place("pc", number(4 * imm8) if imm8 else None, 1, 1, 0), address((pc + 4 & ~3) + 4 * imm8))
    if five < 12:                                                       # 7 and 8
        return "%s %s, [%s, %s]" % (("str", "strh", "strb", "ldrsb", "ldr", "ldrh", "ldrb", "ldrsh")[h >> 9 & 7], a, b, c)
    if five < 18:                                                       # 9 and 10
        name, scale = (("str", 4), ("ldr", 4), ("strb", 1), ("ldrb", 1), ("strh", 2), ("ldrh", 2))[five - 12]
        return "%s %s, %s" % (name, a, place(b, number(imm5 * scale) if imm5 else None, 1, 1, 0))
    if five < 20:                                                       # 11
        return "%s %s, %s" % ("ldr" if five & 1 else "str", high, place("sp", number(4 * imm8) if imm8 else None, 1, 1, 0))
    if five == 20:                                                      # 12
        return "add %s, pc, %s ; %s" % (high, number(4 * imm8), address((pc + 4 & ~3) + 4 * imm8))
    if five == 21:
        return "add %s, sp, %s" % (high, number(4 * imm8))
    if five in (22, 23):
        if h >> 8 == 0xB0:                                              # 13
            return "%s sp, %s" % ("sub" if h >> 7 & 1 else "add", number(4 * (h & 0x7F)))
        if h >> 9 == 0x5A or h >> 9 == 0x5E:                            # 14
            need(h & 0x1FF)
            return "pop " + registers(imm8 | (h >> 8 & 1) << 15) if h >> 11 & 1 else "push " + registers(imm8 | (h >> 8 & 1) << 14)
        need(h >> 8 == 0xBE and arch >= V5TE)
        return "bkpt " + number(imm8)
    if five in (24, 25):                                                # 15
        need(imm8)
        loads_base = five == 25 and imm8 >> (h >> 8 & 7) & 1
        return "%s %s%s, %s" % ("ldm" if five == 25 else "stm", high, "" if loads_base else "!", registers(imm8))
    if five in (26, 27):                                                # 16 and 17
        need(h >> 8 & 15 != 14)
        if h >> 8 & 15 == 15:
            return "svc " + number(imm8)
        return "b%s %s" % (CONDITIONS[h >> 8 & 15], address(pc + 4 + 2 * signed(imm8, 8)))
    if five == 28:                                                      # 18
        return "b " + address(pc + 4 + 2 * signed(h & 0x7FF, 11))
    if five == 30:                                                      # 19
        part = pc + 4 + (signed(h & 0x7FF, 11) << 12)
        if second >> 11 == 31:
            return "bl " + address(part + 2 * (second & 0x7FF))
        if second >> 11 == 29 and not second & 1 and arch >= V5TE:
            return "blx " + address(part + 2 * (second & 0x7FF) & ~3)
        return ".hword 0x%04X ; bl, first half: lr = %s" % (h, address(part))
    if five == 31:
        return ".hword 0x%04X ; bl, second half: lr + 0x%X" % (h, 2 * (h & 0x7FF))
    need(arch >= V5TE and not h & 1)
    return ".hword 0x%04X ; blx, second half: lr + 0x%X" % (h, 2 * (h & 0x7FF))


# ---------------------------------------------------------------- what the tests compare

THUMB_AT, ARM_AT, SPACE_AT = 0x02000000, 0x08000100, 0x03000000
SECONDS = (0x0000, 0xF000, 0xF800, 0xFFFF, 0xE800, 0xEFFE, 0xE801)      # what may follow the first half of a bl


def thumb_block(start, arch):               # each halfword at its place in an image that holds them all; the first halves of bl with each of SECONDS
    lines = []
    for h in range(start, start + 64):
        for second in SECONDS if h >> 11 == 30 else (0,):
            lines.append("%04X %s" % (h, thumb(h, second, THUMB_AT + 2 * h, arch)))
    return lines


# Every combination of bits 27 to 20 and 7 to 4, each with 32 fillings of the rest: conditions, registers, fields that must be zero or one.
SPACE_CONDITIONS = (14, 0, 11, 15)
SPACE_FILLINGS = (0x00000001, 0x00012302, 0x000FF00E, 0x000FFF0F, 0x000F0003, 0x00054700, 0x000D800C, 0x000EEE0E)


def space_words(high):
    return [c << 28 | high << 20 | rest | low << 4 for low in range(16) for c in SPACE_CONDITIONS for rest in SPACE_FILLINGS]


def space_block(high, arch):
    return ["%08X %s" % (w, arm(w, SPACE_AT, arch)) for w in space_words(high)]


def checksum(lines):
    return zlib.crc32("".join(line + "\n" for line in lines).encode())


# Single words: for each row of the table of patterns some with random fields, so that each row of both processors is met, some of pure chance, and the ones that matter.
CHOSEN = """
E0900001 E0B22003 E2700000 E1B00020 E1B00060 E1B00211 E0810392 E0E10392 E0000291 E0203291 E1020091 E10F0000 E128F000 E321F01F E1F100B2 E0D100D1 E19100F2 E8A0001E E25EF004 E1B0F00E
E8FD800F E1A0F00E E16F0F11 E1020051 E1620051 E1003281 E16002E1 E12002A1 E14103C2 E1C200D8 E0C200F8 F5D0F020 E12FFF33 E1200071 EE070F90 EE190F11 EE010F10 E92D4030 E1A04000 E59FC0E8
E1A0E00F E12FFF1C E5840000 E3A00002 EB000003 E5840004 EF060000 E8BD4030 E12FFF1E E3500003 979FF100 EA00000B E3E00000 E3A0C301 E3800003 E58C0304 E5CC0240 E3A0151A E4812004 E2533001
1AFFFFFC E1C120B0 E28F0015 E28CAD06 E1CA00B4 E1DA10B0 E3110C01 E1A00C29 E1CA00BE 159B1010 14871004 E0C600B2 E4C60001 E8806FF0 E8916FF0 E0800100 E15030B8 E14030B8 E51FF004 E51FF000
E5BF1004 E49F1004 E4BF1004 E7910002 E7B10002 E79F100F E6910002 E8B00000 E8BF0001 E89F0001 E89D0001 E8BD0001 E52D0004 E92D0001 E8DD7FFF E8FD7FFF E9CD7FFF E00F0291 E0000F91 E000029F
E02F3291 E020F291 E0800291 E081F392 E08F0392 E1CE00D0 E1C100D0 E1CF00D8 E1CFE0D8 E1C1F0D8 E0E200D8 E0E200B8 E04100F2 E06100B2 E1D1F0B2 E5D1F000 E4B1F004 E4F10004 E6F10002 E5C1F000
E581F000 E1810F92 E320F000 0320F003 E360F000 E120F000 E160F000 E12FF00F E10FF000 E14F0000 E161F00E E369F0FF E32CF20F E1200370 01200071 E12FFF1F E12FFF3F E12FFF3E E16FFF11 E16F0F1F
E1031053 E103F051 E10F1052 E1021F53 E1621F84 E1600F81 E1400F82 E1411382 EE1D0F70 EE17FF7A EE07FF9A EEF10A10 EE300A81 EC510F0F EC410F05 EC500F05 EC5F0F05 EC510E01 ED9F5E01 ED315E02
ECB15E02 EC915E04 EC115E04 ED815E00 EDD15E01 ED8F5E02 EDAF5E02 EE030E44 EE230F45 E7F000F0 E6AF0071 E6BF0F31 E3000001 E3400001 E7C0001F E6FF0F30 F57FF05F F57FF01F F1010200 F10E0140
FA000000 FBFFFFFE FAFFFFFE F5D1F000 F551F004 F7D1F002 F751F102 F7D1F06F F591F000 F4F00000 F320F000 F0800000 FF000000 FE000F10 FC515E02 E1D010B1 E3A004FF E3B004FF E3A00000 E3B00102
E280F008 E24F1008 E29F1008 E08FF100 E08FF001 E15F0000 E15F0010 E15F0F10 E1A0001F E08F0010 E1A00F10 E15FF000 E1B1F000 E1A1F000 E0500F11 E0411371 EAFFFFFE 0A000000 CBFFFFF0 F1200070
"""


def word_list():
    chance = random.Random(4032)
    table = pathlib.Path(__file__).resolve().parents[5] / "src/legacy/arm/third_party/dynarmic/a32_arm.inc"
    words = [int(w, 16) for w in CHOSEN.split()]
    for line in table.read_text(encoding="utf-8").splitlines():         # used to choose words, never to read them
        if not line.startswith("INST("):
            continue
        pattern, since = line.rsplit('"', 2)[1], line[5:7]
        for n in range(7 if since in ("V4", "V5") else 2):
            w = 0
            for k, letter in enumerate(pattern):
                bit = int(letter) if letter in "01" else chance.getrandbits(1)
                if k < 4 and letter in "c-" and n % 3 != 2:
                    bit = (0xE >> (3 - k)) & 1                          # most of them always
                w = w << 1 | bit
            if letter_is_register(pattern) and n % 2 == 0:              # half of them without pc
                for shift in (0, 8, 12, 16):
                    if w >> shift & 15 == 15 and set(pattern[28 - shift:32 - shift]) - set("01") and "x" not in pattern:
                        w ^= 1 << (shift + chance.randrange(4))
            words.append(w)
    words += [chance.getrandbits(32) for _ in range(300)]
    words += [0xE << 28 | chance.getrandbits(28) for _ in range(300)]
    return list(dict.fromkeys(words))


def letter_is_register(pattern):
    return bool(set(pattern) & set("nmtd"))


def quoted(text):
    return '"' + text + '"'


def write():
    here = pathlib.Path(__file__).resolve().parent
    head = "// Made by reference.py, which says what it is.\n"
    lines = []
    for start in range(0, 0x10000, 64):
        four, five = thumb_block(start, V4T), thumb_block(start, V5TE)
        lines.append("{0x%04X, 0x%08Xu, 0x%08Xu, %s}," % (start, checksum(four), checksum(five), quoted(five[0][5:])))
    (here / "thumb.inc").write_text(head + "// first of 64 halfwords, checksum of their text for the ARMv4T and for the ARMv5TE, the text of the first (ARMv5TE)\n" + "\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    lines = []
    for high in range(256):
        lines.append("{0x%02X, 0x%08Xu, 0x%08Xu}," % (high, checksum(space_block(high, V4T)), checksum(space_block(high, V5TE))))
    (here / "arm_space.inc").write_text(head + "// bits 27 to 20, checksum of the text of their 512 words for the ARMv4T and for the ARMv5TE\n" + "\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    lines = []
    for w in word_list():
        four, five = arm(w, ARM_AT, V4T), arm(w, ARM_AT, V5TE)
        lines.append("{0x%08Xu, %s, %s}," % (w, quoted(four), "nullptr" if five == four else quoted(five)))
    (here / "arm_words.inc").write_text(head + '// word, its text for the ARMv4T, and for the ARMv5TE when that is another one. "-": not an instruction\n' + "\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def main():
    if len(sys.argv) == 1:
        return write()
    what, rest = sys.argv[1], [int(a, 16) for a in sys.argv[2:]]
    for arch in (V4T, V5TE):
        print("ARMv4T" if arch == V4T else "ARMv5TE")
        for n in rest:
            print("\n".join(thumb_block(n & ~63, arch) if what == "thumb" else space_block(n, arch) if what == "space" else ["%08X %s" % (n, arm(n, ARM_AT, arch))]))


if __name__ == "__main__":
    main()
