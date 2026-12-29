# The words of the instructions that VIXL's recordings are of, from the tables of the ARMv8 manual (C4.1). The operands always stand in the same registers: the result in v0 or
# x0, the sources in v1, v2 and v3. What a Cortex-A57 has not got is no word here but a reason.

SIZE = {'B': 0, 'H': 1, 'S': 2, 'D': 3}


def arrangement(form):
    """'4S' -> lanes, size of a lane as the instructions write it; a scalar 'S' has 0 lanes."""
    return (int(form[:-1]) if form[:-1] else 0), SIZE[form[-1]]


def bits(form):
    lanes, size = arrangement(form)
    return (lanes or 1) * (8 << size)


def table(text):
    return {name: int(code, 2) for name, code in (row.split() for row in text.strip().split(',') if row.strip())}


# U and the opcode; for floating point also the bit a, which stands above the one for double.
SAME = table('''shadd 000000, sqadd 000001, srhadd 000010, shsub 000100, sqsub 000101, cmgt 000110, cmge 000111, sshl 001000, sqshl 001001, srshl 001010, sqrshl 001011, smax 001100,
    smin 001101, sabd 001110, saba 001111, add 010000, cmtst 010001, mla 010010, mul 010011, smaxp 010100, sminp 010101, sqdmulh 010110, addp 010111, uhadd 100000, uqadd 100001,
    urhadd 100010, uhsub 100100, uqsub 100101, cmhi 100110, cmhs 100111, ushl 101000, uqshl 101001, urshl 101010, uqrshl 101011, umax 101100, umin 101101, uabd 101110, uaba 101111,
    sub 110000, cmeq 110001, mls 110010, pmul 110011, umaxp 110100, uminp 110101, sqrdmulh 110110''')
SAME_FLOAT = table('''fmaxnm 0011000, fmla 0011001, fadd 0011010, fmulx 0011011, fcmeq 0011100, fmax 0011110, frecps 0011111, fminnm 0111000, fmls 0111001, fsub 0111010, fmin 0111110,
    frsqrts 0111111, fmaxnmp 1011000, faddp 1011010, fmul 1011011, fcmge 1011100, facge 1011101, fmaxp 1011110, fdiv 1011111, fminnmp 1111000, fabd 1111010, fcmgt 1111100, facgt 1111101,
    fminp 1111110''')
LOGIC = table('and_ 000, bic 001, orr 010, orn 011, eor 100, bsl 101, bit 110, bif 111')               # U and the field of the size
DIFFERENT = table('''saddl 00000, saddw 00001, ssubl 00010, ssubw 00011, addhn 00100, sabal 00101, subhn 00110, sabdl 00111, smlal 01000, sqdmlal 01001, smlsl 01010, sqdmlsl 01011,
    smull 01100, sqdmull 01101, pmull 01110, uaddl 10000, uaddw 10001, usubl 10010, usubw 10011, raddhn 10100, uabal 10101, rsubhn 10110, uabdl 10111, umlal 11000, umlsl 11010, umull 11100''')
PERMUTE = table('uzp1 001, trn1 010, zip1 011, uzp2 101, trn2 110, zip2 111')
ONE = table('''rev64 000000, rev16 000001, saddlp 000010, suqadd 000011, cls 000100, cnt 000101, sadalp 000110, sqabs 000111, cmgt 001000, cmeq 001001, cmlt 001010, abs 001011, xtn 010010,
    sqxtn 010100, rev32 100000, uaddlp 100010, usqadd 100011, clz 100100, uadalp 100110, sqneg 100111, cmge 101000, cmle 101001, neg 101011, sqxtun 110010, shll 110011, uqxtn 110100''')
ONE_FLOAT = table('''frintn 0011000, frintm 0011001, fcvtns 0011010, fcvtms 0011011, fcvtas 0011100, scvtf 0011101, fcvtn 0010110, fcvtl 0010111, fcmgt 0101100, fcmeq 0101101, fcmlt 0101110,
    fabs 0101111, frintp 0111000, frintz 0111001, fcvtps 0111010, fcvtzs 0111011, urecpe 0111100, frecpe 0111101, frecpx 0111111, fcvtxn 1010110, frinta 1011000, frintx 1011001,
    fcvtnu 1011010, fcvtmu 1011011, fcvtau 1011100, ucvtf 1011101, fcmge 1101100, fcmle 1101101, fneg 1101111, frinti 1111001, fcvtpu 1111010, fcvtzu 1111011, ursqrte 1111100,
    frsqrte 1111101, fsqrt 1111111''')
SHIFT = table('''sshr 000000, ssra 000010, srshr 000100, srsra 000110, shl 001010, sqshl 001110, shrn 010000, rshrn 010001, sqshrn 010010, sqrshrn 010011, sshll 010100, scvtf 011100,
    fcvtzs 011111, ushr 100000, usra 100010, urshr 100100, ursra 100110, sri 101000, sli 101010, sqshlu 101100, uqshl 101110, sqshrun 110000, sqrshrun 110001, uqshrn 110010, uqrshrn 110011,
    ushll 110100, ucvtf 111100, fcvtzu 111111''')
TO_THE_LEFT = {'shl', 'sqshl', 'sshll', 'sli', 'sqshlu', 'uqshl', 'ushll'}
ACROSS = table('saddlv 000011, smaxv 001010, sminv 011010, addv 011011, uaddlv 100011, umaxv 101010, uminv 111010')
ACROSS_FLOAT = table('fmaxnmv 1001100, fmaxv 1001111, fminnmv 1101100, fminv 1101111')
PAIR_FLOAT = table('fmaxnmp 1001100, faddp 1001101, fmaxp 1001111, fminnmp 1101100, fminp 1101111')
ELEMENT = table('''smlal 00010, sqdmlal 00011, smlsl 00110, sqdmlsl 00111, mul 01000, smull 01010, sqdmull 01011, sqdmulh 01100, sqrdmulh 01101, mla 10000, umlal 10010, mls 10100, umlsl 10110,
    umull 11010''')
ELEMENT_FLOAT = table('fmla 00001, fmls 00101, fmul 01001, fmulx 11001')

SCALAR_ONE = table('''fmov 0, fabs 1, fneg 10, fsqrt 11, frintn 1000, frintp 1001, frintm 1010, frintz 1011, frinta 1100, frintx 1110, frinti 1111''')
SCALAR_TWO = table('fmul 0, fdiv 1, fadd 10, fsub 11, fmax 100, fmin 101, fmaxnm 110, fminnm 111, fnmul 1000')
SCALAR_THREE = table('fmadd 00, fmsub 01, fnmadd 10, fnmsub 11')
TO_INTEGER = table('fcvtns 00000, fcvtnu 00001, fcvtas 00100, fcvtau 00101, fcvtps 01000, fcvtpu 01001, fcvtms 10000, fcvtmu 10001, fcvtzs 11000, fcvtzu 11001')

LATER = {'sdot': 'ARMv8.2', 'udot': 'ARMv8.2', 'fmlal': 'ARMv8.2', 'fmlsl': 'ARMv8.2', 'fjcvtzs': 'ARMv8.3', 'sqrdmlah': 'ARMv8.1', 'sqrdmlsh': 'ARMv8.1'}


def absent(mnemonic, forms):
    """Why the processor of the console has no such instruction, or None. `forms`: 4S, D or, of the scalar instructions, d, xs and the like."""
    name = mnemonic.rstrip('2') if mnemonic.startswith(('fml', 'zip')) else mnemonic
    if name in LATER:
        return LATER[name]
    if name.startswith(('frint32', 'frint64')):
        return 'ARMv8.5'
    if name[0] == 'f' or name in ('scvtf', 'ucvtf'):                                                     # arithmetic with halves. Conversions of them are older
        if name.rstrip('2') not in ('fcvtl', 'fcvtn', 'fcvt') and any(f[-1] in 'Hh' for f in forms):
            return 'ARMv8.2, halves'
    return None


def fields(form):
    """The first bits of a word of Advanced SIMD: a vector with its Q, or a scalar."""
    lanes, _ = arrangement(form)
    return 0x5E000000 if not lanes else 0x0E000000 | (bits(form) == 128) << 30


def two_misc(mnemonic, d, n):
    upper, name = mnemonic.endswith('2') and mnemonic not in ONE, mnemonic
    if upper:
        name = mnemonic[:-1]
    if name in ('not_', 'rbit'):
        return fields(d) | 1 << 29 | (name == 'rbit') << 22 | 0x00205800 | 1 << 5
    base = fields(n if name in ('shll', 'fcvtl') else d)                                                 # Q belongs to the side with the small lanes
    if name in ONE:
        code, size = ONE[name], min(arrangement(d)[1], arrangement(n)[1])
        return base | code >> 5 << 29 | size << 22 | 0x00200800 | (code & 31) << 12 | 1 << 5
    code = ONE_FLOAT[name]
    wide = max(arrangement(d)[1], arrangement(n)[1]) == 3
    return base | code >> 6 << 29 | (code >> 5 & 1) << 23 | wide << 22 | 0x00200800 | (code & 31) << 12 | 1 << 5


def three(mnemonic, d, n, m):
    registers = 2 << 16 | 1 << 5
    if mnemonic in LOGIC:
        return fields(d) | LOGIC[mnemonic] >> 2 << 29 | (LOGIC[mnemonic] & 3) << 22 | 0x00201C00 | registers
    if mnemonic in PERMUTE:
        return fields(d) | arrangement(d)[1] << 22 | PERMUTE[mnemonic] << 12 | 0x800 | registers
    if mnemonic in SAME:
        return fields(d) | SAME[mnemonic] >> 5 << 29 | arrangement(d)[1] << 22 | 0x00200400 | (SAME[mnemonic] & 31) << 11 | registers
    if mnemonic in SAME_FLOAT:
        code = SAME_FLOAT[mnemonic]
        return fields(d) | code >> 6 << 29 | (code >> 5 & 1) << 23 | (arrangement(d)[1] == 3) << 22 | 0x00200400 | (code & 31) << 11 | registers
    code = DIFFERENT[mnemonic.rstrip('2')]
    small = min((d, n, m), key=lambda f: arrangement(f)[1])
    return fields(small) | code >> 4 << 29 | arrangement(small)[1] << 22 | 0x00200000 | (code & 15) << 12 | registers


def shift(mnemonic, d, n, number):
    upper = mnemonic.endswith('2')
    name = mnemonic[:-1] if upper else mnemonic
    if name in ('scvtf', 'ucvtf', 'fcvtzs', 'fcvtzu') and number == 0:
        return two_misc(name, d, n)
    small = d if arrangement(d)[1] < arrangement(n)[1] else n
    width = 8 << arrangement(small)[1]
    code = SHIFT[name]
    field = width + number if name in TO_THE_LEFT else 2 * width - number
    return fields(small) | 0x01000000 | code >> 5 << 29 | field << 16 | (code & 31) << 11 | 0x400 | 1 << 5


def with_number(mnemonic, d, n, number):
    """The forms with an operand that is a number: a shift, a lane, or a comparison with zero."""
    if mnemonic == 'dup':
        size = arrangement(n)[1]
        return fields(d) | (number << 1 | 1) << size + 16 | 0x400 | 1 << 5
    if mnemonic.rstrip('2') == 'shll' or number == 0 and mnemonic in ('cmgt', 'cmge', 'cmeq', 'cmle', 'cmlt', 'fcmgt', 'fcmge', 'fcmeq', 'fcmle', 'fcmlt'):
        return two_misc(mnemonic, d, n)
    return shift(mnemonic, d, n, number)


def insert(d, to, source):
    size = arrangement(d)[1]
    return 0x6E000400 | (to << 1 | 1) << size + 16 | source << size + 11 | 1 << 5


def one(mnemonic, d, n):
    lanes, size = arrangement(d)
    if not lanes and arrangement(n)[0] == 2 and (mnemonic == 'addp' or mnemonic in PAIR_FLOAT):          # two lanes become one
        if mnemonic == 'addp':
            return 0x5EF1B820
        code = PAIR_FLOAT[mnemonic]
        return 0x5E300800 | code >> 6 << 29 | (code >> 5 & 1) << 23 | (size == 3) << 22 | (code & 31) << 12 | 1 << 5
    return two_misc(mnemonic, d, n)


def across(mnemonic, d, n, source):
    base = 0x0E300800 | (bits(n) == 128) << 30 | source << 5
    if mnemonic in ACROSS:
        code = ACROSS[mnemonic]
        return base | code >> 5 << 29 | arrangement(n)[1] << 22 | (code & 31) << 12
    code = ACROSS_FLOAT[mnemonic]
    return base | code >> 6 << 29 | (code >> 5 & 1) << 23 | (code & 31) << 12


def by_element(mnemonic, d, n, m, lane):
    size = arrangement(m)[1]
    base = fields(n) | 0x01000000 | 2 << 16 | 1 << 5
    where = lane << 1 if size == 3 else lane << (0 if size == 1 else 1)                                  # as H:L:M
    where = (where >> 2 & 1) << 11 | (where >> 1 & 1) << 21 | (where & 1) << 20 if size != 3 else lane << 11
    if mnemonic in ELEMENT_FLOAT:
        code = ELEMENT_FLOAT[mnemonic]
        return base | code >> 4 << 29 | 1 << 23 | (size == 3) << 22 | (code & 15) << 12 | where
    code = ELEMENT[mnemonic.rstrip('2')]
    return base | code >> 4 << 29 | size << 22 | (code & 15) << 12 | where


# ---- scalar floating point: 's' and 'd', and for the conversions the register that takes the number: 'xd'
def kind(letter):
    return (letter == 'd') << 22


def scalar(mnemonic, form, operands):
    if mnemonic == 'fcvt':
        return 0x1E624020 if form == 'sd' else 0x1E22C020
    if mnemonic == 'fcmp':
        return 0x1E202020 | kind(form[0]) | (8 if form[1:] == 'z' else 2 << 16)
    if operands == 1:
        return 0x1E204020 | kind(form) | SCALAR_ONE[mnemonic] << 15
    if operands == 2:
        return 0x1E220820 | kind(form) | SCALAR_TWO[mnemonic] << 12
    code = SCALAR_THREE[mnemonic]
    return 0x1F020C20 | kind(form) | code >> 1 << 21 | (code & 1) << 15


def to_integer(mnemonic, form, fraction):
    """The conversions to a general register; `fraction`: how many bits behind the point."""
    code, base = TO_INTEGER[mnemonic] << 16, 0x1E000020 | (form[0] == 'x') << 31 | kind(form[1])
    return base | code | (64 - fraction) << 10 if fraction else base | 1 << 21 | code
