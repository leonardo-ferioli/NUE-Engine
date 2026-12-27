# The program nue_xbox_unpack, run as a port runs it: a program of its own that starts it with images and executables it has written.
nue_x86_test(nue_test_legacy_xbox_loader_unpack "${NUE_X86_GUEST_FOLDER}/run.cpp" LINK nue_legacy_xbox_loader ARGUMENTS "$<TARGET_FILE:nue_xbox_unpack>")
target_include_directories(nue_test_legacy_xbox_loader_unpack PRIVATE "${NUE_X86_GUEST_FOLDER}/..")
add_dependencies(nue_test_legacy_xbox_loader_unpack nue_xbox_unpack)
