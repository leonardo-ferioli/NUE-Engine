# Control that does not nest.
#   nue_test_legacy_x86_exceptions_<case>       a guest with __try, catch and setjmp, recompiled without a word of configuration, under a small kernel of the test
#   nue_test_legacy_x86_exceptions_places       what the analysis finds in that guest and in others, and what the generated code says
#   nue_test_legacy_x86_exceptions_activations  the run time by hand
nue_x86_guest_test(nue_test_legacy_x86_exceptions
    GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp"
    TEST "${NUE_X86_GUEST_FOLDER}/run.cpp" "${NUE_X86_GUEST_FOLDER}/run_scenes.cpp"
    CASES seh_except seh_finally seh_retry seh_recursive seh_inside divide abandon cxx_catch cxx_nested cxx_rounds longjmp longjmp_loops)
nue_x86_test(nue_test_legacy_x86_exceptions_places "${NUE_X86_GUEST_FOLDER}/places.cpp" LINK nue_x86_tools nue_x86_assembler)
nue_x86_test(nue_test_legacy_x86_exceptions_activations "${NUE_X86_GUEST_FOLDER}/activations.cpp" LINK nue_legacy_x86)
nue_x86_test(nue_test_legacy_x86_exceptions_before "${NUE_X86_GUEST_FOLDER}/before.cpp" LINK nue_x86_tools ARGUMENTS
    "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_x86_first_guest" "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_x86_analysis_guest_guest"
    "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_x86_integer_guest" "${CMAKE_CURRENT_BINARY_DIR}/nue_test_legacy_x86_x87_guest_guest")
