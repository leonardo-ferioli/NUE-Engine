# Writes vadd_vsub.bin: what an ARM11 answered to vadd.f32 and vsub.f32 over 58 x 58 operands in its four rounding modes, with flush to zero and default NaN. Not part of
# the build.
#
#   python -I make.py <vfp_vadd_f32.inc> <vfp_vsub_f32.inc>
#
# The two files are tests/A32/ of Dynarmic, https://github.com/azahar-emu/dynarmic, commit a46601580d5512d324104f985b5f0209dc980ddc, Copyright (C) 2017 merryhime, 0BSD
# (src/legacy/arm/third_party/dynarmic/LICENSE.txt). They have one line for each case, {FPSCR before, n, m, result, FPSCR after}, always in the same order, so the operands
# stand here once:
#
#   words, little-endian: 0x31504656, the number of modes (4), of operands (58), of operations (2); FPSCR before, one for each mode; the operands
#   for each operation: a word for each result, by mode, n, m; then a byte for each, the lowest of FPSCR after. Its other bits are always those from before
import pathlib
import re
import struct
import sys


def rows(path):
    for line in pathlib.Path(path).read_text().splitlines():
        if line.startswith("{"):
            yield tuple(int(x, 16) for x in re.findall(r"0x[0-9a-f]+", line))


def main():
    operations = [list(rows(path)) for path in sys.argv[1:3]]
    modes = list(dict.fromkeys(row[0] for row in operations[0]))
    operands = list(dict.fromkeys(row[1] for row in operations[0]))
    out = struct.pack("<4I", 0x31504656, len(modes), len(operands), len(operations)) + struct.pack("<%dI" % len(modes + operands), *modes, *operands)
    order = [(mode, n, m) for mode in modes for n in operands for m in operands]
    for table in operations:
        assert [row[:3] for row in table] == order and all(row[4] >> 8 == row[0] >> 8 for row in table)
        out += b"".join(struct.pack("<I", row[3]) for row in table) + bytes(row[4] & 0xFF for row in table)
    (pathlib.Path(__file__).resolve().parent / "vadd_vsub.bin").write_bytes(out)


main()
