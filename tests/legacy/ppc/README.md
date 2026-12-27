# Tests of `legacy_ppc`

- `test_*.cpp`: one program each, `nue_test_legacy_ppc_<name>`.
- `<folder>/guest.cmake`: tests with recompiled code. `nue_ppc_guest_test(<name> GUEST <program that writes the guest> TEST <program that runs it> [OPTIONS <toml>] [CASES ...])`
  is in `src/legacy/ppc/cmake/modules.cmake`; `first/` is the example. Every module's test folder may have such folders. With `PROGRAMS <a> <b>` a guest is several
  programs that are recompiled apart (a game and its modules): `pair/` is the example.
- `flow/`: every form of branch, tail calls, save helpers, hooks, a second host thread (`run.cpp`); `setjmp` and threads over fibers (`twice_*`); the files the
  recompiler writes (`output.cpp`). `flow/machine.hpp` is what any guest of these tests needs to run.
- `flat/`: functions that jump through LR and CTR to places inside, and are entered there. `relocatable/`: a module without addresses, linked by the test at two places.
- `refuse/`: what the recompiler does not take, with its message and exit code, and the same as stops at run time.
- `guest_asm.hpp`: instructions from the recompiler's table, functions with names, the finished `Program`.
