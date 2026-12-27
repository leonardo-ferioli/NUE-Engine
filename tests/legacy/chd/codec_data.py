#!/usr/bin/env python3
"""Writes codec_data.inc: one hunk of a compact disc and one of a DVD, compressed by the libraries that chdman uses or by others that write the same formats.

    python codec_data.py <path of 7z> > codec_data.inc          (Python 3.14 or later, for compression.zstd)

The test makes the same bytes with test_pattern() of chd_writer.hpp and expects them back. Nothing else runs this script: the repository holds what it wrote.
  Deflate      zlib, raw, level 9: codes made for the data, which the small encoder of the test does not write
  LZMA         7-Zip, whose encoder is the one of the LZMA SDK that chdman has: a raw stream without a mark at its end, lc 3, lp 0, pb 2. It lies in the .7z file behind 32 bytes, as long as the
               field at byte 12 says when the header of the archive is not compressed
  Zstandard    the library in Python, level 19
"""
import lzma
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

import compression.zstd as zstd


def pattern(frame, i):
    return ((i // 64) * 3 + (i % 64) * ((frame & 1) + 1)) & 0xFF


def deflate(data):
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    return c.compress(data) + c.flush()


def lzma_raw(data, dictionary, seven):
    with tempfile.TemporaryDirectory() as folder:
        name = Path(folder) / "hunk.bin"
        name.write_bytes(data)
        archive = Path(folder) / "hunk.7z"
        subprocess.run([seven, "a", "-bso0", "-bsp0", "-mhc=off", f"-m0=lzma:a=1:lc=3:lp=0:pb=2:d={dictionary}b", str(archive), str(name)], check=True)
        file = archive.read_bytes()
    stream = file[32:32 + struct.unpack_from("<Q", file, 12)[0]]
    head = bytes([0x5D]) + struct.pack("<IQ", dictionary, len(data))          # with a length, a stream needs no mark at its end
    assert lzma.decompress(head + stream, format=lzma.FORMAT_ALONE) == data
    return stream


def array(name, data):
    print(f"inline const uint8_t {name}[{len(data)}] = {{")
    for i in range(0, len(data), 40):
        print("    " + ",".join(str(b) for b in data[i:i + 40]) + ",")
    print("};")


def main():
    seven = sys.argv[1]
    sys.stdout.reconfigure(newline="\n")
    cd = bytes(pattern(f, i) for f in range(8) for i in range(2352))
    dvd = bytes(pattern(f, i) for f in range(2) for i in range(2048))
    print("// Written by codec_data.py, which says how: test_pattern() for 8 frames of 2352 bytes (cd) and 2 of 2048 (dvd), and 768 bytes of 0 (the subcode of 8 frames), compressed.")
    array("cd_deflate", deflate(cd))
    array("cd_lzma", lzma_raw(cd, 24576, seven))
    array("cd_zstd", zstd.compress(cd, 19))
    array("subcode_zstd", zstd.compress(bytes(768), 19))
    array("dvd_deflate", deflate(dvd))
    array("dvd_lzma", lzma_raw(dvd, 4096, seven))
    array("dvd_zstd", zstd.compress(dvd, 19))


main()
