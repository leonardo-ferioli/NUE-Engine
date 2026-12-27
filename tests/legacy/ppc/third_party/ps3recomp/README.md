# Known answers for the Cell, after ps3recomp

`rules.hpp` says what the Cell's integer and floating-point instructions do and what they are tried with, after `tests/guest/gen_vectors.py` of
[ps3recomp](https://github.com/sp00nznet/ps3recomp) at `e85647a33ce5f9391788f0e3f52ab395a7fe6a89`: the same rules, operands, immediates and rotates, written over from Python to C++. MIT
(`LICENSE`), Copyright (c) 2026 Ned Heller / sp00nznet.

There the answers are computed once and written into a C file with inline assembly; here the test computes them when it runs. Only `tests/legacy/ppc/conformance/cell` uses it.
