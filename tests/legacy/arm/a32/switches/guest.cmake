# Every form of a switch, found without help, recompiled and run, on the ARMv4T and on the ARMv5TE.
nue_arm_guest_test(nue_test_legacy_arm_a32_switches GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" PROGRAMS switches4 switches5)

# A program in C++ as clang compiles it for the three processors, in both states, for speed and for size. The compiler of the build does it when it can make ARM code and lld is there;
# otherwise there is no such test, and the message says so.
if(NOT DEFINED NUE_ARM_COMPILED_GUESTS)
    set(probe "${CMAKE_CURRENT_BINARY_DIR}/compiled_probe")
    file(MAKE_DIRECTORY "${probe}")
    file(WRITE "${probe}/probe.cpp" "extern \"C\" int run(int a) { return a + 1; }\n")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" --target=armv4t-none-eabi -ffreestanding -nostdlib -static -fuse-ld=lld -Wl,-e,run -o "${probe}/probe.elf" "${probe}/probe.cpp"
        RESULT_VARIABLE failed OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if(failed)
        message(STATUS "ARM consoles: no guest from a compiler, because this one cannot make ARM programs: ${said}")
        set(NUE_ARM_COMPILED_GUESTS OFF CACHE INTERNAL "")
    else()
        set(NUE_ARM_COMPILED_GUESTS ON CACHE INTERNAL "")
    endif()
endif()
if(NUE_ARM_COMPILED_GUESTS AND TARGET nue_arm_recomp)
    set(name nue_test_legacy_arm_a32_compiled)
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}.elf")
    file(MAKE_DIRECTORY "${folder}")
    set(programs "")
    set(files "")
    set(quoted "")
    set(each "")
    set(headers "")
    foreach(processor v4t v5te v6k)
        foreach(state arm thumb)
            foreach(goal O2 Os)
                set(program "${processor}_${state}_${goal}")
                add_custom_command(OUTPUT "${folder}/${program}.elf"
                    COMMAND "${CMAKE_CXX_COMPILER}" --target=arm${processor}-none-eabi -m${state} -${goal} -std=c++17 -ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-unwind-tables
                        -fno-asynchronous-unwind-tables -fno-threadsafe-statics -fomit-frame-pointer -ffunction-sections -fdata-sections -mfloat-abi=soft -nostdlib -static -fuse-ld=lld
                        -Wl,--gc-sections -Wl,-T,${NUE_ARM_GUEST}/compiled/program.ld -o "${folder}/${program}.elf" "${NUE_ARM_GUEST}/compiled/program.cpp"
                    DEPENDS "${NUE_ARM_GUEST}/compiled/program.cpp" "${NUE_ARM_GUEST}/compiled/program.ld" COMMENT "${program}: a guest from C++" VERBATIM)
                list(APPEND programs ${program})
                list(APPEND files "${folder}/${program}.elf")
                string(APPEND quoted "\"${program}\", ")
                string(APPEND each " X(${program})")
                string(APPEND headers "#include \"${program}.h\"\n")
            endforeach()
        endforeach()
    endforeach()
    string(REGEX REPLACE ", $" "" quoted "${quoted}")
    file(CONFIGURE OUTPUT "${folder}/compiled_names.h" CONTENT "#define COMPILED_FOLDER \"${folder}\"\n#define COMPILED_NAMES ${quoted}\n#define COMPILED_EACH(X)${each}\n" @ONLY)
    file(CONFIGURE OUTPUT "${folder}/compiled_headers.h" CONTENT "${headers}" @ONLY)
    # Problems are for the test of the symbols; the program is made and run all the same.
    file(CONFIGURE OUTPUT "${folder}/options.toml" CONTENT "allow_problems = true\n" @ONLY)
    nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/compiled/guest.cpp" TEST "${NUE_ARM_GUEST}/compiled/run.cpp" PROGRAMS ${programs} OPTIONS "${folder}/options.toml")
    nue_arm_test(${name}_symbols "${NUE_ARM_GUEST}/compiled/symbols.cpp" LINK nue_arm_tools)
    target_include_directories(${name}_symbols PRIVATE "${folder}")
    target_include_directories(${name}_make PRIVATE "${folder}")
    target_include_directories(${name} PRIVATE "${folder}")
    add_custom_target(${name}_elf DEPENDS ${files})
    add_dependencies(${name}_make ${name}_elf)
    add_dependencies(${name}_symbols ${name}_elf)
    set_source_files_properties("${NUE_ARM_GUEST}/compiled/guest.cpp" PROPERTIES OBJECT_DEPENDS "${files}")            # another program: another guest
endif()
