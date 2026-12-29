# The register combiners' shaders against somebody else's combiners in C (third_party/xboxrecomp_combiner, MIT, docs/THIRD_PARTY_XBOX.md).
set(combiner "${NUE_X86_GUEST_FOLDER}/../third_party/xboxrecomp_combiner")
set_source_files_properties("${combiner}/nv2a_combiner.c" PROPERTIES COMPILE_OPTIONS "-w")
nue_x86_test(nue_test_legacy_xbox_gfx_fragment_other_combiner "${NUE_X86_GUEST_FOLDER}/other_combiner.cpp" "${combiner}/nv2a_combiner.c" LINK nue_legacy_xbox_gfx)
target_include_directories(nue_test_legacy_xbox_gfx_fragment_other_combiner PRIVATE "${NUE_X86_GUEST_FOLDER}/.." "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(nue_test_legacy_xbox_gfx_fragment_other_combiner SYSTEM PRIVATE "${combiner}")
