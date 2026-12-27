# The integer, string, atomic and system instructions.
#   nue_test_legacy_x86_ops_*           the helpers of generated code against results computed another way
#   nue_test_legacy_x86_integer_<case>  a guest with every one of them, recompiled as an Xbox title is (hardware from 0xF0000000 on, a second view of memory there)
#   nue_test_legacy_x86_refuses         what the tool says of an instruction this processor does not have
foreach(part arith shift string atomic state)
    set(source "${NUE_X86_GUEST_FOLDER}/test_${part}.cpp")
    nue_x86_test(nue_test_legacy_x86_ops_${part} "${source}" LINK nue_legacy_x86)
endforeach()
nue_x86_test(nue_test_legacy_x86_refuses "${NUE_X86_GUEST_FOLDER}/test_refuses.cpp" LINK nue_x86_tools nue_x86_assembler)

file(GLOB runs CONFIGURE_DEPENDS "${NUE_X86_GUEST_FOLDER}/run*.cpp")
nue_x86_guest_test(nue_test_legacy_x86_integer
    GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp"
    OPTIONS "${NUE_X86_GUEST_FOLDER}/guest.toml"
    TEST ${runs}
    CASES flags conditions partial muldiv shifts bits strings stack_games switch atomic system)
