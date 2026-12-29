# system/rtl: the kernel's run-time library

57 exports that need nothing but memory: counted strings, letters, numbers as text, 64-bit arithmetic, dates, errors, critical sections, `sprintf`. The exceptions and the stack
(`RtlRaiseException`, `RtlUnwind`, `RtlCaptureContext` and the others) are in [`seh/`](../seh/README.md); cryptography is in [`xc/`](../xc/README.md).

Nothing of the host's C library that knows a locale, a time zone or a code page is asked for a result: a title gets the same bytes on every machine.

## Implemented

| | |
|---|---|
| `letters` | capitals and small letters, 8 and 16 bits: the pairs of Unicode 2.0 (Latin, Greek, Cyrillic, Armenian, Roman numerals, circled and full-width letters). A byte is the character of Unicode with the same number: the console has no code pages |
| `ansi_strings` `unicode_strings` | begin, free, copy, append, compare, change the case. Which ones write a zero and which do not, what is left when there is no room, lengths of 16 bits |
| `conversions` | between the two, with strings and without; allocated or into the title's memory |
| `integers` | text to number and back in the bases 2, 8, 10 and 16; prefixes; a width with zeros |
| `memory` `arithmetic` | fill, move, compare, by bytes and by words; 64-bit product and quotients; byte order; generic access masks |
| `time_fields` | dates from 1601 to 30828, and what the kernel answers outside of them |
| `status` | `RtlNtStatusToDosError`: 732 statuses of the ranges that the kernel has, faults that are their own error, statuses that carry an error inside |
| `critical_sections` | the counters in the title's memory; who waits longest is next, and nobody comes in between; the two with a critical region |
| `print` `format` `format_float` | `RtlSprintf` `RtlSnprintf` `RtlVsprintf` `RtlVsnprintf`, and the text of `DbgPrint`: `d i u o x X p c C s S Z f e E g G n`, with `h l ll w I32 I64`, flags, widths and precisions |

## Accepted and ignored

- A letter of `format` without a meaning is printed as it is, as Microsoft's library does.
- A width or a precision above 65536 counts as 65536.

## Missing

Nothing of the 57.

## Where it differs from the console

- **A critical section that was never initialized** but says "free" (`LockCount` -1 among zeros) gets its event when the first thread has to wait. The console's thread would wait at an
  event made of zeros.
- **`RtlUnicodeStringToInteger` of an empty string** answers `C000000D` and the number 0, as today's Windows does. Not measured on a console.
- **An error that a status has only in later Windows** (537 to 993 and a few others) is not given: the answer is 317, and a line in the log names the status once.

Taken from the documented behaviour of Windows and of its C library, not measured on a console: the `sprintf` family (halves up after 17 digits, three digits of exponent, `1.#INF`), the
numbers as text, `RtlExtendedMagicDivide`, `RtlMapGenericMask`, `RtlCreateUnicodeString`, the letters above U+00FF, the errors of the statuses.

## Where the behaviour comes from

Prototypes and structures are nxdk's (CC0-1.0). The answers that the tests call "console" are those that `xbox_kernel_test_suite` (GPL-3.0, read, nothing copied) was written from: they are
numbers measured on a machine. `case_table.inc` and `status_table.inc` are written by `tools/tables.py`, which asks a Windows for the answer of each character and each status and leaves out
what is younger than the console. The texts of `sprintf` were compared with those of `msvcrt.dll`: 361,680 numbers in the formats `%f %e %g`.

## Tests

Through the address in the import table, as recompiled code calls. All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title of the console has
run on this part yet.

| `nue_test_legacy_xbox_system_...` | |
|---|---|
| `rtl_letters` | all bytes, pairs of each alphabet, characters without one; the whole table as a sum, and back |
| `rtl_ansi` `rtl_unicode` | each function with room, without it, exactly at the end; what is behind the text afterwards |
| `rtl_conversions` | both ways, sizes, prefixes, signs, bases, widths |
| `rtl_memory` | memory, arithmetic with signs and without, division by zero, masks |
| `rtl_time` | the limits measured on a console; every day of 400 years, there and back |
| `rtl_status` | the statuses of files and waits one by one; the whole table as a sum |
| `rtl_printf` | flags, widths, precisions, sizes; fractions, infinities; the last byte of the room |
| `rtl_critical_sections` | the counters, three threads at one section, a section handed over, one made of zeros |
| `rtl_exports` | that the 74 exports of this folder and `xc/` are there |
