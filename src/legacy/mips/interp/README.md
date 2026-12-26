# An interpreter of MIPS guest code

The instructions of the family's processors, one at a time, on the same contexts, memory and `ops/` functions as recompiled code. It is the reference of the recompiler's tests: a guest function run both ways must leave the same
registers and memory. It can also run code that nobody saw at build time, behind `Host::missing`; whether a game does is its project's choice, and off by default.

Module `nue_legacy_mips_interp`, option `NUE_WITH_LEGACY_MIPS_INTERP`. State: nothing is written yet.
