# From ps3recomp

[ps3recomp](https://github.com/sp00nznet/ps3recomp) at `e85647a33ce5f9391788f0e3f52ab395a7fe6a89`, MIT (`LICENSE`), Copyright (c) 2026 Ned Heller / sp00nznet. What NUE took from
`runtime/spu/spu_helpers.h`, and where it is:

- the 32 numbers of `frest` and the 64 of `frsqest`, and the rule for their exponents: `include/nue_legacy/cell_spu/ops/estimate.h`. They are numbers of the hardware;
- that `fi` fits lanes of 32 bits when one knows whether the result is below 1: the same file, written anew;
- what `cflts` and `cfltu` do with zeros and with scales that no assembler writes, which its authors measured on a console: `ops/float_exact.h`, written anew.

The measured rows themselves are test data: `tests/legacy/cell_spu/third_party/ps3recomp`.
