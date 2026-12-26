# Tests of `legacy_ppc`

- `test_*.cpp`: one program each, `nue_test_legacy_ppc_<name>`.
- `<folder>/guest.cmake`: tests with recompiled code. `nue_ppc_guest_test(<name> GUEST <program that writes the guest> TEST <program that runs it> [OPTIONS <toml>] [CASES ...])`
  is in `src/legacy/ppc/cmake/modules.cmake`; `first/` is the example. Another module uses the same function from a `guests.cmake` in its own test folder.
- `guest_asm.hpp`: instructions from the recompiler's table, functions with names, the finished `Program`.
