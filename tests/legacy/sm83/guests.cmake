# The cartridges that the tests of translated code run: made by make_*.cpp, translated by nue_sm83_recomp, compiled. BANKS are the banks that a guest has code in, whether the tool finds all of it or not.

# As long as analyse/ is not written (package sm83-analyse) they are translated by nue_sm83_walk: the same tool with a plain walk from what the configuration names (emit_walk.cpp). When it is there this is nue_sm83_recomp
# by itself, and these lines and emit_walk.cpp can go.
set(NUE_SM83_TOOL nue_sm83_recomp)
file(STRINGS "${NUE_SM83_TEST_REPOSITORY}/src/legacy/sm83/analyse/analysis.cpp" NUE_SM83_NO_ANALYSIS REGEX "^// Not written yet")
if(NUE_SM83_NO_ANALYSIS)
    set(NUE_SM83_TOOL nue_sm83_walk)
    add_executable(nue_sm83_walk "${NUE_SM83_TEST_REPOSITORY}/src/legacy/sm83/main.cpp" "${CMAKE_CURRENT_LIST_DIR}/emit_walk.cpp")
    target_link_libraries(nue_sm83_walk PRIVATE nue_sm83_recomp_parts)
    nue_legacy_compile_options(nue_sm83_walk)
endif()

nue_sm83_guest(sm83_multiply MAKER make_guests.cpp BANKS 0 TOOL ${NUE_SM83_TOOL})
set(NUE_TEST_LINK_guests nue_guest_sm83_multiply)
foreach(guest bcd table inline_arguments push_ret oam_dma_routine overlap stack_as_data ei_di halt halt_no_ime halt_bug priority request_by_hand ei_halt hooked)
    nue_sm83_guest(sm83_${guest} FROM sm83_multiply BANKS 0 TOOL ${NUE_SM83_TOOL})
    list(APPEND NUE_TEST_LINK_guests nue_guest_sm83_${guest})
endforeach()
foreach(guest far_call own_bank_switch straddle views)
    nue_sm83_guest(sm83_${guest} FROM sm83_multiply BANKS 0 1 2 3 TOOL ${NUE_SM83_TOOL})
    list(APPEND NUE_TEST_LINK_guests nue_guest_sm83_${guest})
endforeach()
nue_sm83_guest(sm83_patched_operand FROM sm83_multiply BANKS 0 RAM TOOL ${NUE_SM83_TOOL})          # with the file for code in memory, which has nothing in it unless the configuration names some
list(APPEND NUE_TEST_LINK_guests nue_guest_sm83_patched_operand)

nue_sm83_guest(sm83_single MAKER make_single.cpp BANKS 0 1 TOOL ${NUE_SM83_TOOL})
set(NUE_TEST_LINK_single nue_guest_sm83_single)
nue_sm83_guest(sm83_random MAKER make_random.cpp BANKS 0 1 2 3 TOOL ${NUE_SM83_TOOL})
set(NUE_TEST_LINK_random nue_guest_sm83_random)

# What the tool has to refuse, with a message that says what is wrong, and with an exit code that stops a build.
set(NUE_SM83_MADE "${CMAKE_CURRENT_BINARY_DIR}/guest_sm83_multiply")
function(nue_sm83_refused name configuration expression)
    add_test(NAME nue_test_legacy_sm83_${name} COMMAND ${NUE_SM83_TOOL} "${NUE_SM83_MADE}/${configuration}.toml")
    set_tests_properties(nue_test_legacy_sm83_${name} PROPERTIES PASS_REGULAR_EXPRESSION "${expression}")
endfunction()
nue_sm83_refused(missing_rom missing_rom "ERROR: unable to load the ROM: cannot open .*nothing.gb")
nue_sm83_refused(wrong_rom wrong_rom "refused.gb is not the ROM that the configuration is for")
nue_sm83_refused(bad_entry refused_entry "ERROR: failing because of the problems above")
nue_sm83_refused(bad_entry_says_where refused_entry "00:0200: ")
nue_sm83_refused(bad_bank_says_where refused_bank "09:4000: ")
nue_sm83_refused(bad_hook_says_where refused_hook "00:0208: no instruction was found where the hook f is")
nue_sm83_refused(bad_key refused_key "unknown key .adress. in")
foreach(configuration missing_rom wrong_rom refused_entry refused_bank refused_hook refused_key)
    add_test(NAME nue_test_legacy_sm83_${configuration}_fails COMMAND ${NUE_SM83_TOOL} "${NUE_SM83_MADE}/${configuration}.toml")
    set_tests_properties(nue_test_legacy_sm83_${configuration}_fails PROPERTIES WILL_FAIL TRUE)
endforeach()
