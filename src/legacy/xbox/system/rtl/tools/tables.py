# Writes case_table.inc and status_table.inc from the answers of a Windows (RtlUpcaseUnicodeChar, RtlDowncaseUnicodeChar, RtlNtStatusToDosErrorNoTeb), without what
# Windows learnt after the kernel of 2001. Run on Windows, in this folder's parent:  python tools/tables.py
import ctypes

nt = ctypes.WinDLL('ntdll')

# ---- letters. The kernel's table is of the time of Unicode 2.0: the pairs in which one character is younger do not count, nor U+0280, whose capital was named later.
YOUNGER = '''01F6-01F9 0218-024F 02A9-02AF 0370-0373 0376-0377 037B-037F 03CF 03D7-03E1 03F4-0400 040D 0450 045D 048A-048F 04C5-04C6 04C9-04CA 04CD-04CF 04EC-04ED 04F6-04F7
04FA-052F 0560 0588 10C7 10CD 10F7-10FF 13A0-13FD 1C80-1CBF 1D00-1D9A 1E9C-1E9F 1EFA-1EFF 2139 213C-2149 214E 2183-2184 2C00-2D2D A640-A7FA'''.split()
younger = set()
for r in YOUNGER:
    first, _, last = r.partition('-')
    younger.update(range(int(first, 16), int(last or first, 16) + 1))
younger.add(0x0280)


def mapping(function):
    function.argtypes, function.restype = [ctypes.c_wchar], ctypes.c_wchar
    pairs = {}
    for c in range(0x80, 0x10000):
        if not 0xD800 <= c < 0xE000:
            to = ord(function(chr(c)))
            if to != c and c not in younger and to not in younger:
                pairs[c] = to
    return pairs


def runs(pairs):
    out = []                                                    # [first, last, step, distance]
    for c, to in sorted(pairs.items()):
        r = out[-1] if out else None
        if r and to - c == r[3] and (c - r[1] == r[2] or (r[0] == r[1] and c - r[1] <= 2)):
            r[1], r[2] = c, c - r[1]
        else:
            out.append([c, c, 1, to - c])
    return out


def write_runs(f, name, table):
    f.write(f'inline constexpr CaseRun {name}[] = {{\n')
    line = '   '
    for first, last, step, distance in table:
        item = f' {{0x{first:04X}, 0x{last:04X}, {step}, {distance}}},'
        if len(line) + len(item) > 150:
            f.write(line + '\n')
            line = '   '
        line += item
    f.write(line + '\n};\n')


with open('case_table.inc', 'w', newline='\n') as f:
    f.write('// Written by tools/tables.py. {first, last, step, distance to the other case}, in order; the ASCII letters are not here.\n')
    write_runs(f, 'kToUpper', runs(mapping(nt.RtlUpcaseUnicodeChar)))
    write_runs(f, 'kToLower', runs(mapping(nt.RtlDowncaseUnicodeChar)))

# ---- statuses. Later versions of Windows gave errors of their own, 537 to 993, to statuses that had none, and changed a few more.
RANGES = ((0x00000102, 0x0000010D), (0x40000002, 0x4000000D), (0x40020056, 0x40020056), (0x400200AF, 0x400200AF), (0x80000001, 0x80000027), (0x80000288, 0x80000289),
          (0xC0000001, 0xC0000388), (0xC0020001, 0xC0020063), (0xC0030001, 0xC003000C), (0xC0030059, 0xC0030061))
NONE = 317
LATER = {0xC0000036, 0xC00000E9, 0xC0000160, 0xC0000227, 0xC0000279, 0xC000027B, 0xC000027C, 0xC00002BA, 0xC00002D3, 0xC000030C, 0xC000030D, 0xC0000354, 0xC000035D, 0xC000035E,
         0xC0000371, 0xC0000372, 0xC0000373, 0xC0000374, 0x80000023, 0x80000024, 0x80000025}
CHANGED = {0xC000000E: 2}
to_error = nt.RtlNtStatusToDosErrorNoTeb
to_error.argtypes, to_error.restype = [ctypes.c_uint32], ctypes.c_uint32


def error_of(status):
    e = to_error(status)
    return CHANGED.get(status, NONE if status in LATER or 537 <= e <= 993 else e)


with open('status_table.inc', 'w', newline='\n') as f:
    f.write('// Written by tools/tables.py: the error of each status of a range, in order. 317 (ERROR_MR_MID_NOT_FOUND): it has none.\n')
    for first, last in RANGES:
        f.write(f'inline constexpr uint32_t kErrors{first:08X}[] = {{\n')
        values = [error_of(s) for s in range(first, last + 1)]
        for row in range(0, len(values), 16):
            f.write('    ' + ' '.join((f'0x{v:08X},' if v > 0xFFFF else f'{v},') for v in values[row:row + 16]) + f'    // {(first + row) & 0xFFFF:04X}\n')
        f.write('};\n')
    f.write('inline constexpr StatusRange kStatusRanges[] = {\n')
    for first, _ in RANGES:
        f.write(f'    {{0x{first:08X}, kErrors{first:08X}}},\n')
    f.write('};\n')
