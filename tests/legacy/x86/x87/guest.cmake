# The x87 unit. The helpers against tables, integer arithmetic and, on x86-64, the processor that runs the test; then recompiled guests.
foreach(test moves arithmetic functions images processor)
    nue_x86_test(nue_test_legacy_x86_x87_${test} "${NUE_X86_GUEST_FOLDER}/${test}.cpp" LINK nue_legacy_x86)
endforeach()
nue_x86_guest_test(nue_test_legacy_x86_x87_guest GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp" TEST "${NUE_X86_GUEST_FOLDER}/run.cpp")
