# Berkeley SoftFloat 3e, for the 80-bit format

The arithmetic of the x87 unit (`include/nue_legacy/x64/x64_x87.h`), compiled into `nue::legacy_x64`: `long double` on PlayStation 4 is that format, and ARM has nothing like it.

| Folder | What it is |
|---|---|
| `source/` | from [ucb-bar/berkeley-softfloat-3](https://github.com/ucb-bar/berkeley-softfloat-3) at `5c06db33fc1e2130f67c045327b0ec949032df1d`, untouched: `extF80_add sub mul div sqrt roundToInt`, `extF80_to_f32 f64 i64`, and what they call. `source/include/` is whole; `source/8086/` is its choice of NaNs for the 8087 and its successors |
| `COPYING.txt` | its licence, BSD-3-Clause |
| `nue/`, `sources.cmake` | NUE's: the header SoftFloat asks every program for, the functions the unit calls, the list of files |

The commit is the one before 16-bit "brain" floats came in: those exist only for the SSE choice of NaNs.
