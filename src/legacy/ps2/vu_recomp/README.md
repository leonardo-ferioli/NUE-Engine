# PlayStation 2: vu_recomp

Programs of the vector units translated to C++ on the developer's machine (`nue_ps2_vu_recomp`). A game uploads its programs while it runs, but it has a small fixed set of them: a port collects the ones it meets
(`VectorUnit::met`), translates them, and gives them back with `VectorUnit::add_natives`; what has no translation is interpreted (`ps2/vu`).

Module `nue_legacy_ps2_vu_recomp`, option `NUE_WITH_LEGACY_PS2_VU_RECOMP`, tests `nue_test_legacy_ps2_vu_recomp_*`. The family is described in [src/legacy/mips/README.md](../../mips/README.md).

State: the folder; nothing is written yet.
