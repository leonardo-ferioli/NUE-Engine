# Tests of `legacy_ppc`

- `test_*.cpp`: one program each, `nue_test_legacy_ppc_<name>`.
- `<folder>/guest.cmake`: tests with recompiled code. `nue_ppc_guest_test(<name> GUEST <program that writes the guest> TEST <program that runs it> [OPTIONS <toml>] [CASES ...])`
  is in `src/legacy/ppc/cmake/modules.cmake`; `first/` is the example. Every module's test folder may have such folders. With `PROGRAMS <a> <b>` a guest is several
  programs that are recompiled apart (a game and its modules): `pair/` is the example.
- `guest_asm.hpp`: instructions from the recompiler's table, functions with names, the finished `Program`.
