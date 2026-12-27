// A piece of a recompiled function: three divisions with a change of the rounding before the second and the third. test_system.cpp compiles it and looks at the quotients;
// cases_system.cpp has the recompiler translate the same instructions, and the build stops if it writes anything else than this, white space aside.
//   divss xmm0, xmm3;  ldmxcsr [rdi];  divss xmm1, xmm3;  stmxcsr [rsi];  ldmxcsr [rdi+4];  divss xmm2, xmm3
NUE_GUEST_CODE(
    {
    x64_divss(c.v[0], c.v[3]);
    }
    x64_mode_barrier(c); x64_ldmxcsr(c, X64_LOAD(uint32_t, (uint64_t(c.r[7]))), (guest_image + 0x4)); x64_mode_barrier(c);
    {
    x64_divss(c.v[1], c.v[3]);
    }
    X64_STORE(uint32_t, (uint64_t(c.r[6])), c.mxcsr);
    x64_mode_barrier(c); x64_ldmxcsr(c, X64_LOAD(uint32_t, (uint64_t(c.r[7]) + 0x4ull)), (guest_image + 0xe)); x64_mode_barrier(c);
    {
    x64_divss(c.v[2], c.v[3]);
    }
)
