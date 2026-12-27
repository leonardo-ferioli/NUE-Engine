# Exceptions in a whole title, under the kernel of the system module.
#   taken       every kind of block and jump, one after the other; the title keeps what each returned
#   unhandled   an exception that no filter takes: the run ends with a report
#   bug_check   the title gives up itself
nue_x86_guest_test(nue_test_legacy_xbox_title_exceptions UNPACK GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp" TEST "${NUE_X86_GUEST_FOLDER}/run.cpp"
    OPTIONS "${NUE_X86_SOURCE_ROOT}/src/legacy/xbox/bridge/recomp.toml" LINK nue_legacy_xbox_system CASES taken unhandled bug_check)
