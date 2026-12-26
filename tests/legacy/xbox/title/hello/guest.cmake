nue_x86_guest_test(nue_test_legacy_xbox_title_hello UNPACK GUEST "${NUE_X86_GUEST_FOLDER}/make_guest.cpp" TEST "${NUE_X86_GUEST_FOLDER}/run.cpp"
    OPTIONS "${NUE_X86_SOURCE_ROOT}/src/legacy/xbox/bridge/recomp.toml" LINK nue_legacy_xbox_system)
