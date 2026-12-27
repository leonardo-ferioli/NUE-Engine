# The analysis inside the whole tool: a guest whose functions are found by every search, and whose `switch` has every shape, recompiled, compiled and run.
nue_x86_guest_test(nue_test_legacy_x86_analysis_guest GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp" TEST "${NUE_X86_GUEST_FOLDER}/run.cpp" FILES 2)
