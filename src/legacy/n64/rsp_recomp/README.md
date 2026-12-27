# Nintendo 64: rsp_recomp

Microcode of the signal processor translated to C++ on the developer's machine (`nue_n64_rsp_recomp`), for the ports that want more speed than the interpreter of `n64/rsp` gives. A translated microcode takes its place
through `Rsp::set_native`; without one the interpreter runs the same program.

Module `nue_legacy_n64_rsp_recomp`, option `NUE_WITH_LEGACY_N64_RSP_RECOMP`, tests `nue_test_legacy_n64_rsp_recomp_*`. The family is described in [src/legacy/mips/README.md](../../mips/README.md).

State: the folder; nothing is written yet.
