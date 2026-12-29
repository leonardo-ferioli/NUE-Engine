#!/usr/bin/env python3
# cases.inc out of Dynarmic's tests of single instructions (tests/A64/a64.cpp, fp_min_max.cpp and fibonacci.cpp, 0BSD): the words, the registers before, the registers after.
#
#   python -I make_cases.py <folder of Dynarmic> > cases.inc
#
# Its tests are written as calls of its JIT, all alike, so they can be read line by line. What reads as something else is an error here, not a case that is silently lost;
# what cannot be a case of recompiled code stands in LEFT_OUT with its reason.
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'traces'))
import words

RET, HERE = 0xD65F03C0, 0x14000000          # Dynarmic ends a test at an endless loop, a function ends with ret

LEFT_OUT = {
    'CNTPCT_EL0': 'counts the instructions between two readings of the clock, and recompiled code does not count them',
    'This is an infinite loop if fast dispatch is enabled': 'an endless loop, about the cache of the JIT',
    'Cache Maintenance Instructions': 'dc ivac is for the operating system alone, and what is looked at is what the JIT was told',
    'rand2': 'loads and stores at any address, among 1,000 instructions of which some are of ARMv8.2; not run by Dynarmic either unless somebody asks for it',
}
LEFT_OUT_FILES = [
    ('misaligned_page_table.cpp', 1, 'the page table of the JIT'),
    ('test_invalidation.cpp', 2, 'code that is written over while it runs, and the cache of the JIT'),
    ('fuzz_with_unicorn.cpp', 4, 'random words beside Unicorn, which is GPL'),
    ('verify_unicorn.cpp', 3, 'tests of Unicorn'),
]
# Registers that are addresses. The first one is put into the test's own memory, on a multiple of 16, and the others as far from it as they were.
ADDRESSES = {
    '128-bit exclusive read/write': [3],
    'Optimization failure when folding ADD': [5],
    'Memory access (fastmem)': [0, 1, 2, 3],
}
# Words of a test that came with later processors than the recompiler's: it says so when it meets them. The word goes, and so does the register that it alone writes.
LATER = {'FABS': (0x4EF8F804, 4, 'fabs v4.8h, v0.8h, a word of this test, came with ARMv8.2')}
# Checked by nobody there: what the instructions leave when every register begins as 0. Worked out by hand.
OURS = {
    'Isolated GetNZCVFromOp': [('x', n, v) for n, v in [(0, 0xA80), (1, 0), (2, 0), (3, 4), (4, 0), (8, 0), (21, 0), (22, 0xD98), (23, 0xA80), (25, 0), (26, 0xA80), (27, 0), (28, 0xD98)]],
}
FIBONACCI = [(0xA9BE7BFD, 'stp x29, x30, [sp, #-32]!'), (0xA9014FF4, 'stp x20, x19, [sp, #16]'), (0x910003FD, 'mov x29, sp'), (0x2A0003F3, 'mov w19, w0'), (0x71000400, 'subs w0, w0, #1'),
             (0x5400008B, 'b.lt zero'), (0x540000A1, 'b.ne recurse'), (0x52800020, 'mov w0, #1'), (0x14000008, 'b end'), (0x2A1F03E0, 'zero: mov w0, wzr'), (0x14000006, 'b end'),
             (0x97FFFFF5, 'recurse: bl start'), (0x2A0003F4, 'mov w20, w0'), (0x51000A60, 'sub w0, w19, #2'), (0x97FFFFF2, 'bl start'), (0x0B140000, 'add w0, w0, w20'),
             (0xA9414FF4, 'end: ldp x20, x19, [sp, #16]'), (0xA8C27BFD, 'ldp x29, x30, [sp], #32'), (RET, 'ret')]


def assembled(mnemonic, arguments):
    """The word of a call of oaknut's assembler: three registers alike, two, or a move from or to FPSR."""
    if mnemonic == 'MRS':
        return 0xD53B4420 | int(re.match(r'X(\d+)', arguments).group(1))
    if mnemonic == 'MSR':
        return 0xD51B4420 | 31                                                      # always xzr
    operands = re.findall(r'V(\d+)\.([BHSD])(\d+)\(\)', arguments)
    assert len({(letter, lanes) for _, letter, lanes in operands}) == 1, arguments
    letter, lanes = operands[0][1], int(operands[0][2])
    wide = int(lanes * (8 << words.SIZE[letter]) == 128)
    name, size, r = mnemonic.lower(), words.SIZE[letter], [int(o[0]) for o in operands]
    if len(r) == 2:
        code = words.ONE[name]
        return wide << 30 | (code >> 5) << 29 | 0x0E200800 | size << 22 | (code & 31) << 12 | r[1] << 5 | r[0]
    if name in words.PERMUTE:
        return wide << 30 | 0x0E000800 | size << 22 | r[2] << 16 | words.PERMUTE[name] << 12 | r[1] << 5 | r[0]
    code = words.SAME[name]
    return wide << 30 | (code >> 5) << 29 | 0x0E200400 | size << 22 | r[2] << 16 | (code & 31) << 11 | r[1] << 5 | r[0]


def number(text):
    return int(text.strip().replace("'", ''), 0)


def vector(text, constants):
    """{low, high}, Vector{low, high}, Vector{low} or vectors[k]."""
    named = re.fullmatch(r'vectors\[(\d+)\]', text.strip())
    if named:
        return constants[int(named.group(1))]
    inside = re.fullmatch(r'(?:Vector)?\{(.*)\}', text.strip()).group(1).split(',')
    return tuple(number(v) for v in inside) + (0,) * (2 - len(inside))


class Run:
    def __init__(self, name=''):
        self.name, self.before, self.after = name, [], []


class Reader:
    """One TEST_CASE: its words, and one Run for each of its sections or calls of Run()."""

    def __init__(self, name, body):
        self.name, self.words, self.runs, self.constants, self.places = name, [], [], [], 0
        common = Run()
        sections = list(re.finditer(r'    SECTION\("([^"]+)"\) \{\n(.*?)\n    \}\n', body, re.S))
        if sections and 'jit.Run' in sections[0].group(2):
            self.read(body[:sections[0].start()], common)
            for s in sections:
                run = Run(s.group(1))
                run.before = list(common.before)
                self.read(s.group(2), run)
                self.runs.append(run)
        else:
            for s in sections:
                body = body.replace(s.group(0), '')                                 # the monitor of the JIT: with it and without it are the same to us
            self.read(body, common)

    def read(self, body, run):
        lines = []
        for line in body.split('\n'):
            line = line.strip()
            word = re.fullmatch(r'env\.code_mem\.emplace_back\((0x[0-9a-fA-F]+)\);(?:\s*//\s*(.*))?', line) or re.fullmatch(r'env\.MemoryWrite32\(\d+, (0x[0-9a-fA-F]+)\);\s*//\s*(.*)', line)
            call = re.fullmatch(r'code\.(\w+)\((.*)\);', line)
            if word:
                self.words.append((int(word.group(1), 16), re.sub(r'\s+', ' ', re.sub(r'^0x\w\w : ', '', word.group(2) or '')).strip()))
            elif call:
                self.words.append((assembled(call.group(1), call.group(2)), call.group(1) + ' ' + call.group(2).replace('oaknut::SystemReg::', '').replace('()', '')))
            else:
                lines.append(re.sub(r'\s*//.*', '', line))
        for statement in filter(None, (s.strip() for s in re.split(r';\s*', ' '.join(lines)))):
            run = self.statement(statement, run)

    def statement(self, s, run):
        def match(pattern):
            self.m = re.fullmatch(pattern, s)
            return self.m
        address = ADDRESSES.get(self.name, [])
        if match(r'(REQUIRE|CHECK)\((.*)\)'):
            self.check(self.m.group(2), run)
        elif s == 'jit.Run()':
            if not self.runs and not run.name:
                self.runs.append(run)
        elif match(r'jit\.SetVectors\(std::array<Vector, 32>\{\}\)'):               # everything begins again from 0
            run = Run('again')
            self.runs.append(run)
        elif match(r'jit\.SetRegister\((\d+), (\w+)\)'):
            n, v = int(self.m.group(1)), number(self.m.group(2))
            run.before.append(('address' if n in address else 'x', n, v))
        elif match(r'jit\.SetVector\((\d+), (.*)\)'):
            run.before.append(('v', int(self.m.group(1)), *vector(self.m.group(2), self.constants)))
        elif match(r'jit\.SetSP\((.*)\)'):
            if self.m.group(1).startswith('0x'):
                run.before.append(('x', 31, number(self.m.group(1))))
        elif match(r'jit\.Set(Fpcr|Fpsr|Pstate)\((\w+)\)'):
            run.before.append(({'Fpcr': 'fpcr', 'Fpsr': 'fpsr', 'Pstate': 'flags'}[self.m.group(1)], number(self.m.group(2))))
        elif match(r'constexpr std::array<Vector, \d+> vectors = \{(.*)\}'):
            self.constants = [vector(v, []) for v in re.findall(r'Vector\{[^}]*\}', self.m.group(1))]
        elif match(r'env\.code_mem = \{(.*)\}'):
            self.words[:0] = [(number(w), '') for w in self.m.group(1).split(',')]  # what is added to them stands behind them
        elif match(r'memcpy\(backing_memory \+ (\w+), "(.*)", 57\)'):
            run.before.append(('bytes', number(self.m.group(1)), self.m.group(2)))
        else:
            assert re.match(r'jit\.SetPC\(0\)|env\.ticks_left|A64TestEnv env|A64::Jit|A64::UserConfig|conf|oaknut::Vector|ExclusiveMonitor|constexpr size_t|char buffer|void\* buffer|size_t buffer|'
                            r'char\* backing|A64FastmemTestEnv|Dynarmic::A64|memset|$', s), self.name + ': ' + s
        return run

    def check(self, s, run):
        def match(pattern):
            self.m = re.fullmatch(pattern, s)
            return self.m
        address = ADDRESSES.get(self.name, [])
        if match(r'jit\.GetPC\(\) == \d+'):
            self.places += 1
        elif match(r'jit\.GetRegister\((\d+)\) == (\w+)'):
            n = int(self.m.group(1))
            run.after.append(('address' if n in address else 'x', n, number(self.m.group(2))))
        elif match(r'jit\.GetVector\((\d+)\) == (.*)'):
            run.after.append(('v', int(self.m.group(1)), *vector(self.m.group(2), self.constants)))
        elif match(r'\(jit\.GetPstate\(\) & 0xF0000000\) == (\w+)') or match(r'jit\.GetPstate\(\) == (\w+)'):
            run.after.append(('flags', number(self.m.group(1))))
        elif match(r'jit\.GetFpsr\(\) == (\w+)'):
            run.after.append(('fpsr', number(self.m.group(1))))
        elif match(r'FP::FPSR\{jit\.GetFpsr\(\)\}\.QC\(\) == (true|false)'):
            run.after.append(('saturated', 32, int(self.m.group(1) == 'true')))
        elif match(r'FP::FPSR\{\(uint32_t\)jit\.GetRegister\((\d+)\)\}\.QC\(\) == ([01])'):
            run.after.append(('saturated', int(self.m.group(1)), int(self.m.group(2))))
        elif match(r'env\.MemoryRead64\((\w+)\) == (\w+)'):
            run.after.append(('long', number(self.m.group(1)), number(self.m.group(2))))
        elif match(r'strncmp\(backing_memory \+ (\w+), backing_memory \+ (\w+), 23\) == 0'):
            source = next(b for b in run.before if b[0] == 'bytes' and b[1] == number(self.m.group(1)))
            run.after.append(('bytes', number(self.m.group(2)), source[2][:23]))
        else:
            raise SystemExit(f'{self.name}: {s}')


def call(step, prefix):
    texts = [step[0]] + [f'"{v}"' if isinstance(v, str) else str(v) if v < 256 else f'0x{v:X}' for v in step[1:]]
    return f'.{prefix}{texts[0]}({", ".join(texts[1:])})'


def write(name, code, runs, out):
    out.append(f'program("{name}", {{')
    if any(text for _, text in code):
        for word, text in code:
            out.append(f'    0x{word:08X},' + (f'  // {text}' if text else ''))
    else:
        for at in range(0, len(code), 12):
            out.append('    ' + ' '.join(f'0x{word:08X},' for word, _ in code[at:at + 12]))
    out.append('});')
    for run in runs:
        line = f'run("{run.name}")' if run.name else 'run()'
        for text in [call(s, '') for s in run.before] + [call(s, 'want_') for s in run.after]:
            if len(line) + len(text) > 170:
                out.append(line)
                line = '   '
            line += text
        out.append(line + ';')
    out.append('')


def main():
    folder = os.path.join(sys.argv[1], 'tests', 'A64')
    read = lambda name: open(os.path.join(folder, name), encoding='utf-8').read().replace('\r\n', '\n')
    out, left_out, places = [], [], 0
    for test in re.finditer(r'^TEST_CASE\("A64: ([^"]+)"[^\n]*\{\n(.*?)^\}\n', read('a64.cpp'), re.S | re.M):
        name, body = test.group(1), test.group(2)
        if name in LEFT_OUT:
            left_out.append((name, 1, LEFT_OUT[name]))
            continue
        case = Reader(name, body)
        case.runs[0].after += OURS.get(name, [])
        if name in LATER:
            later, register, why = LATER[name]
            assert later in [w for w, _ in case.words]
            case.words = [w for w in case.words if w[0] != later]
            case.runs[0].after = [a for a in case.runs[0].after if a[:2] != ('v', register)]
            left_out.append((name, 0, why))
        assert case.words and case.runs and all(r.after for r in case.runs), name
        code = [(RET, 'RET, where it was B .') if word == HERE else (word, text) for word, text in case.words]
        write(name, code if code[-1][0] == RET else code + [(RET, 'RET' if code[-1][1] else '')], case.runs, out)
        places += case.places

    table = read('fp_min_max.cpp')
    lists = re.split(r'const std::vector unidirectional_test_cases', table)
    rows = [re.findall(r'TestCase\{(0x\w+), (0x\w+), (0x\w+), (0x\w+), (0x\w+), (0x\w+)\}', part) for part in lists]
    out += ['// a, b and the four results. In these the order of a and b makes no difference;', 'static constexpr Row kBothWays[] = {']
    out += [f'    {{{", ".join(r)}}},' for r in rows[0]] + ['};', '// here the first of two values that are no number wins.', 'static constexpr Row kOneWay[] = {']
    out += [f'    {{{", ".join(r)}}},' for r in rows[1]] + ['};', '']
    for name, word, column in re.findall(r'TEST_CASE\("A64: ([^"]+)", "\[a64\]"\) \{\n    run_test\((0x\w+), .* return test_case\.(\w+); \}\);', table):
        out.append(f'program("{name}", {{0x{int(word, 16):08X}, 0x{RET:08X}}});')
        out.append(f'smaller_or_larger(kBothWays, kOneWay, &Row::{column});')
    out.append('')
    write('fibonacci', FIBONACCI, [], out)
    out.pop()
    out += [f'run().x(0, {n}).want_x(0, {v});' for n, v in re.findall(r'cpu\.SetRegister\(0, (\d+)\);.*?REQUIRE\(cpu\.GetRegister\(0\) == (\d+)\);', read('fibonacci.cpp'), re.S)] + ['']
    left_out += LEFT_OUT_FILES

    print('''// Written by make_cases.py from tests/A64 of Dynarmic (https://github.com/azahar-emu/dynarmic, commit a46601580d5512d324104f985b5f0209dc980ddc): a64.cpp, fp_min_max.cpp and
// fibonacci.cpp. Copyright (c) 2018, 2022, 2023 MerryMage, SPDX-License-Identifier: 0BSD; the text of the licence is src/legacy/arm/third_party/dynarmic/LICENSE.txt.
//
// Each program is a function. A run begins with everything 0; what .x(), .v() and the others say is set before it, what .want_...() says is looked at after it.
''')
    print('\n'.join(out))
    print('\n'.join(f'left_out("{name}", {count}, "{why}");' for name, count, why in left_out))
    print(f'where_it_ended({places});')


main()
