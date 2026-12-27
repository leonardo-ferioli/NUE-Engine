# Each guest of this folder is recompiled twice, as the programs `plain` (plain.toml: no pass) and `fast` (fast.toml: all of them), and both run in one test.
set(here "${CMAKE_CURRENT_LIST_DIR}")
set(ppc "${NUE_PPC_TEST_FOLDER}")
foreach(cpu 750 cell)
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_every_${cpu} GUEST "${here}/every_make_${cpu}.cpp" TEST "${here}/every_run.cpp" PROGRAMS plain fast FILES 4)
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_wild_${cpu} GUEST "${here}/wild_make_${cpu}.cpp" TEST "${here}/wild_run.cpp" PROGRAMS plain fast FILES 2)
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_ways_${cpu} GUEST "${here}/ways/make_${cpu}.cpp" TEST "${here}/ways/run.cpp" PROGRAMS plain fast)
    # The first guest, setjmp and thread switches, functions that stay in the context: with the tests they have.
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_first_${cpu} GUEST "${ppc}/first/guest_${cpu}.cpp" TEST "${ppc}/first/run.cpp" OPTIONS "${here}/locals.toml")
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_twice_${cpu} GUEST "${ppc}/flow/twice_${cpu}.cpp" TEST "${ppc}/flow/twice_run.cpp" OPTIONS "${here}/elsewhere/twice.toml")
    nue_ppc_guest_test(nue_test_legacy_ppc_passes_flat_${cpu} GUEST "${ppc}/flat/guest_${cpu}.cpp" TEST "${ppc}/flat/run.cpp" OPTIONS "${here}/elsewhere/flat.toml")
endforeach()
# Some of the options without the others.
nue_ppc_guest_test(nue_test_legacy_ppc_passes_some_750 GUEST "${here}/wild_make_750.cpp" TEST "${here}/wild_run.cpp" PROGRAMS plain fast FILES 2 OPTIONS "${here}/some/kept/options.toml")
nue_ppc_guest_test(nue_test_legacy_ppc_passes_some_cell GUEST "${here}/wild_make_cell.cpp" TEST "${here}/wild_run.cpp" PROGRAMS plain fast FILES 2 OPTIONS "${here}/some/scratch/options.toml")
# Whether the comparison of the random functions notices a copy that is missing: `lost` is `fast` with copies that can be left out one by one.
if(TARGET nue_ppc_recomp)
    set(wild nue_test_legacy_ppc_passes_wild_750)
    set(name nue_test_legacy_ppc_passes_lost_750)
    set(from "${CMAKE_CURRENT_BINARY_DIR}/${wild}.guest")
    set(to "${CMAKE_CURRENT_BINARY_DIR}/${name}.guest")
    set(code "${to}/lost.0.cpp" "${to}/lost.1.cpp" "${to}/lost.module.cpp")
    file(MAKE_DIRECTORY "${to}")
    add_executable(nue_test_legacy_ppc_lose_copies "${here}/lose_copies.cpp")
    nue_ppc_options(nue_test_legacy_ppc_lose_copies)
    add_custom_command(OUTPUT ${code} "${to}/lost.h" "${to}/ppc_config.h"
        COMMAND nue_test_legacy_ppc_lose_copies "${from}/code/fast" "${to}" 2
        DEPENDS nue_test_legacy_ppc_lose_copies "${from}/code/fast/fast.0.cpp" "${from}/code/fast/fast.1.cpp" "${from}/code/fast/fast.module.cpp" "${from}/code/fast/fast.h"
        COMMENT "${name}: numbering the copies" VERBATIM)
    nue_ppc_test(${name} "${here}/wild_run.cpp" ${code} "${to}/lost.h" "${from}/code/plain/plain.0.cpp" "${from}/code/plain/plain.1.cpp" "${from}/code/plain/plain.module.cpp"
        LINK nue_legacy_ppc ARGUMENTS "${from}")
    target_compile_definitions(${name} PRIVATE NUE_PASSES_LOST=1)
    target_compile_options(${name} PRIVATE -O1)                         # the comparison counts here, and not the code
    target_include_directories(${name} PRIVATE "${from}/code/plain" "${to}" "${ppc}")
    set_source_files_properties(${code} PROPERTIES COMPILE_OPTIONS "-Wno-unused-label;-Wno-unused-variable;-Wno-parentheses-equality;-Wno-unused-value")
    add_dependencies(${name} ${wild})
endif()
nue_ppc_guest_test(nue_test_legacy_ppc_passes_relocatable GUEST "${ppc}/relocatable/make.cpp" TEST "${ppc}/relocatable/run.cpp" PROGRAMS game rel OPTIONS "${here}/elsewhere/relocatable/options.toml")
if(TARGET nue_ppc_tools)
    nue_ppc_test(nue_test_legacy_ppc_passes_text "${here}/text.cpp" LINK nue_ppc_tools)
    target_include_directories(nue_test_legacy_ppc_passes_text PRIVATE "${NUE_PPC_TEST_FOLDER}")
endif()
