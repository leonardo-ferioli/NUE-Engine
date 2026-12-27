# legacy_sh: interpreter

`sh::interp::Interpreter` (`include/nue_legacy/sh/interp/interpreter.hpp`): the instructions of both processors, one at a time from guest memory. It is the reference of the recompiler's tests, and it can
run code that nobody saw when the program was translated, if a port asks for it. By default a program stops at such code, with its address.

Module `nue_legacy_sh_interp`, option `NUE_WITH_LEGACY_SH_INTERP`, tests `nue_test_legacy_sh_interp_*`.

State: the header; the interpreter is not written yet.
