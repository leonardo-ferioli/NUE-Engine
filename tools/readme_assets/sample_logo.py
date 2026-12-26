"""Samples the NUE wordmark (assets/nue-logo-dark.png) into a small coverage grid.

Needs nothing but the standard library. Writes logo_grid.txt next to this file: one line per row, '#' where the
wordmark is. gen_assets.py draws the wordmark from that grid, so the PNG is only read when the logo changes.
"""
import struct, sys, zlib, os

def read_png(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, ihdr = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR": ihdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT": idat.append(body)
        pos += 12 + n
    w, h, depth, ctype, _, _, interlace = ihdr
    assert depth == 8 and interlace == 0 and ctype in (2, 6), ihdr
    bpp = 4 if ctype == 6 else 3
    return w, h, bpp, zlib.decompress(b"".join(idat))

def rows(w, h, bpp, raw):
    stride = w * bpp
    prev = bytearray(stride)
    p = 0
    for _ in range(h):
        f = raw[p]; cur = bytearray(raw[p + 1:p + 1 + stride]); p += 1 + stride
        if f == 1:
            for i in range(bpp, stride): cur[i] = (cur[i] + cur[i - bpp]) & 255
        elif f == 2:
            for i in range(stride): cur[i] = (cur[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                a = cur[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + ((a + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                a = cur[i - bpp] if i >= bpp else 0
                b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                cur[i] = (cur[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        yield cur
        prev = cur

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "assets", "nue-logo-dark.png")
    cols = 360
    w, h, bpp, raw = read_png(src)
    step = w / cols
    nrows = round(h / step)
    wanted = {int((r + 0.5) * step): r for r in range(nrows)}
    grid = [""] * nrows
    for y, row in enumerate(rows(w, h, bpp, raw)):
        r = wanted.get(y)
        if r is None: continue
        line = []
        for c in range(cols):
            x = int((c + 0.5) * step) * bpp
            if bpp == 4: on = row[x + 3] > 127 and (row[x] + row[x + 1] + row[x + 2]) > 380
            else: on = (row[x] + row[x + 1] + row[x + 2]) > 380
            line.append("#" if on else ".")
        grid[r] = "".join(line)
    open(os.path.join(here, "logo_grid.txt"), "w", newline="\n").write("\n".join(grid) + "\n")
    print(w, h, bpp, "->", cols, "x", nrows)

main()
