# legacy_xbox_loader: nue_legacy_xbox_loader (static library) and nue_xbox_unpack, which prepares an executable or a disc for nue_x86_recomp (development machines only).
nue_x86_part(xbox_loader)
if(NOT ANDROID AND NOT IOS)
    add_executable(nue_xbox_unpack tools/unpack.cpp tools/program.cpp tools/disc.cpp)
    nue_x86_options(nue_xbox_unpack)
    target_link_libraries(nue_xbox_unpack PRIVATE nue_legacy_xbox_loader)
endif()
