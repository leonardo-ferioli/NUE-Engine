# Quantised loads and stores through GQRs that are read at run time: as GameCube and Wii are recompiled, as the Wii U is, and with ordered memory.
set(here "${CMAKE_CURRENT_LIST_DIR}")
set(parts "${here}/run.cpp" "${here}/values.cpp" "${here}/known.cpp" "${here}/places.cpp")
nue_ppc_guest_test(nue_test_legacy_ppc_quantized_gekko GUEST "${here}/make_gekko.cpp" TEST ${parts} OPTIONS "${here}/dol.toml")
nue_ppc_guest_test(nue_test_legacy_ppc_quantized_espresso GUEST "${here}/make_espresso.cpp" TEST ${parts} OPTIONS "${here}/wiiu.toml")
nue_ppc_guest_test(nue_test_legacy_ppc_quantized_ordered GUEST "${here}/make_gekko.cpp" TEST ${parts} OPTIONS "${here}/ordered.toml")

# The same guest with static_gqr on and off, through the recompiler: on.toml, off.toml.
nue_ppc_guest_test(nue_test_legacy_ppc_quantized_static GUEST "${here}/static_make.cpp" TEST "${here}/fixed_run.cpp" PROGRAMS on off)

# And with what the analysis has to find said by the test's own program, which recompiles the guest itself.
if(TARGET nue_ppc_tools)
    set(fixed nue_test_legacy_ppc_quantized_fixed)
    set(fixed_folder "${CMAKE_CURRENT_BINARY_DIR}/${fixed}.guest")
    set(fixed_code "")
    set(fixed_headers "")
    foreach(form on off)
        list(APPEND fixed_code "${fixed_folder}/code/${form}/${form}.0.cpp" "${fixed_folder}/code/${form}/${form}.module.cpp")
        list(APPEND fixed_headers "${fixed_folder}/code/${form}/${form}.h" "${fixed_folder}/code/${form}/ppc_config.h")
    endforeach()
    add_executable(${fixed}_make "${here}/fixed_make.cpp")
    nue_ppc_options(${fixed}_make)
    target_include_directories(${fixed}_make PRIVATE "${NUE_PPC_SOURCE_ROOT}/tests" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc")
    target_link_libraries(${fixed}_make PRIVATE nue_ppc_tools)
    add_custom_command(OUTPUT ${fixed_code} ${fixed_headers}
        COMMAND ${fixed}_make "${fixed_folder}"
        COMMAND ${CMAKE_COMMAND} -E touch ${fixed_code} ${fixed_headers}
        DEPENDS ${fixed}_make COMMENT "${fixed}: recompiling its guest" VERBATIM)
    nue_ppc_test(${fixed} "${here}/fixed_run.cpp" ${fixed_code} ${fixed_headers} LINK nue_legacy_ppc ARGUMENTS "${fixed_folder}")
    target_include_directories(${fixed} PRIVATE "${fixed_folder}/code/on" "${fixed_folder}/code/off" "${NUE_PPC_SOURCE_ROOT}/tests/legacy/ppc")
    set_source_files_properties(${fixed_code} PROPERTIES COMPILE_OPTIONS "-Wno-unused-label;-Wno-unused-variable")
endif()
