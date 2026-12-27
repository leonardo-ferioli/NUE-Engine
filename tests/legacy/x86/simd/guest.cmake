# MMX and SSE.
#   nue_test_legacy_x86_simd_{mmx,sse,convert,estimates}   the helpers of mmx.h and sse.h against integer arithmetic and doubles
#   nue_test_legacy_x86_simd_processor                     the same helpers against the unit of an x86-64 host
#   nue_test_legacy_x86_simd_coverage                      the tool translates every encoding of the two sets, and names every one of SSE2
#   nue_test_legacy_x86_simd_guest                         a recompiled guest: every instruction with registers and with memory, and programs as titles have them
foreach(test mmx sse convert estimates processor)
    nue_x86_test(nue_test_legacy_x86_simd_${test} "${NUE_X86_GUEST_FOLDER}/${test}.cpp" LINK nue_legacy_x86)
endforeach()
nue_x86_test(nue_test_legacy_x86_simd_coverage "${NUE_X86_GUEST_FOLDER}/coverage.cpp" LINK nue_x86_tools nue_x86_assembler)
nue_x86_guest_test(nue_test_legacy_x86_simd_guest
    GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp"
    OPTIONS "${NUE_X86_GUEST_FOLDER}/guest.toml"
    TEST "${NUE_X86_GUEST_FOLDER}/run.cpp" "${NUE_X86_GUEST_FOLDER}/run_instructions.cpp" "${NUE_X86_GUEST_FOLDER}/run_programs.cpp"
    CASES instructions programs)
