# Every form of a switch, recompiled and run. The first one is explained by the options.
nue_arm_guest_test(nue_test_legacy_arm_a64_switches GUEST "${NUE_ARM_GUEST}/guest.cpp" TEST "${NUE_ARM_GUEST}/run.cpp" OPTIONS "${NUE_ARM_GUEST}/options.toml")

# A program in C++ as clang compiles it for a 64-bit processor, in several ways. The compiler of the build does it when it can make ARM code and lld is there; otherwise there is
# no such test, and the message says so.
#   O0, O1, O2, Os    with unwind tables, like the module of a game: they say where each function begins and how long it is
#   O2_words          tables of switches with four bytes for each case, as older compilers make them
#   .._alone          without the tables: the analysis gets the place of one function
if(NOT DEFINED NUE_ARM64_COMPILED_GUESTS)
    set(probe "${CMAKE_CURRENT_BINARY_DIR}/compiled64_probe")
    file(MAKE_DIRECTORY "${probe}")
    file(WRITE "${probe}/probe.cpp" "extern \"C\" int run(int a) { return a + 1; }\n")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" --target=aarch64-none-elf -ffreestanding -fPIE -nostdlib -fuse-ld=lld -Wl,-pie -Wl,--no-dynamic-linker -Wl,-e,run -o "${probe}/probe.elf" "${probe}/probe.cpp"
        RESULT_VARIABLE failed OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if(failed)
        message(STATUS "ARM consoles: no 64-bit guest from a compiler, because this one cannot make such programs: ${said}")
        set(NUE_ARM64_COMPILED_GUESTS OFF CACHE INTERNAL "")
    else()
        set(NUE_ARM64_COMPILED_GUESTS ON CACHE INTERNAL "")
    endif()
endif()
if(NUE_ARM64_COMPILED_GUESTS AND TARGET nue_arm_recomp)
    set(name nue_test_legacy_arm_a64_compiled)
    # Not `folder`: that is what the function that reads this file calls the folder of the tests.
    set(elves "${CMAKE_CURRENT_BINARY_DIR}/${name}.elf")
    file(MAKE_DIRECTORY "${elves}")
    set(programs O0 O1 O2 Os O2_words O0_alone O2_alone Os_alone)
    set(files "")
    set(quoted "")
    set(each "")
    set(headers "")
    foreach(program IN LISTS programs)
        string(REGEX REPLACE "_.*$" "" goal "${program}")
        set(more "")
        if(program MATCHES "_words$")
            set(more -mllvm -aarch64-enable-compress-jump-tables=0)
        endif()
        add_custom_command(OUTPUT "${elves}/${program}.elf"
            COMMAND "${CMAKE_CXX_COMPILER}" --target=aarch64-none-elf -${goal} ${more} -DCOMPILED_GUEST=1 -std=c++17 -ffreestanding -fno-builtin -fexceptions -fasynchronous-unwind-tables -fno-rtti
                -fno-threadsafe-statics -mgeneral-regs-only -fPIE -nostdlib -fuse-ld=lld -Wl,-pie -Wl,--no-dynamic-linker -Wl,--eh-frame-hdr -Wl,-e,run
                -o "${elves}/${program}.elf" "${NUE_ARM_GUEST}/compiled/program.cpp"
            DEPENDS "${NUE_ARM_GUEST}/compiled/program.cpp" COMMENT "${program}: a 64-bit guest from C++" VERBATIM)
        list(APPEND files "${elves}/${program}.elf")
        string(APPEND quoted "\"${program}\", ")
        string(APPEND each " X(${program})")
        string(APPEND headers "#include \"${program}.h\"\n")
    endforeach()
    string(REGEX REPLACE ", $" "" quoted "${quoted}")
    file(CONFIGURE OUTPUT "${elves}/compiled64_names.h" CONTENT "#define COMPILED_FOLDER \"${elves}\"\n#define COMPILED_NAMES ${quoted}\n#define COMPILED_EACH(X)${each}\n" @ONLY)
    file(CONFIGURE OUTPUT "${elves}/compiled64_headers.h" CONTENT "${headers}" @ONLY)
    # Problems are for the test of the symbols; the program is made and run all the same.
    file(CONFIGURE OUTPUT "${elves}/options.toml" CONTENT "allow_problems = true\n" @ONLY)
    nue_arm_guest_test(${name} GUEST "${NUE_ARM_GUEST}/compiled/guest.cpp" TEST "${NUE_ARM_GUEST}/compiled/run.cpp" PROGRAMS ${programs} OPTIONS "${elves}/options.toml")
    nue_arm_test(${name}_symbols "${NUE_ARM_GUEST}/compiled/symbols.cpp" LINK nue_arm_tools)
    target_include_directories(${name}_symbols PRIVATE "${elves}")
    target_include_directories(${name}_make PRIVATE "${elves}")
    target_include_directories(${name} PRIVATE "${elves}")
    add_custom_target(${name}_elf DEPENDS ${files})
    add_dependencies(${name}_make ${name}_elf)
    add_dependencies(${name}_symbols ${name}_elf)
    set_source_files_properties("${NUE_ARM_GUEST}/compiled/guest.cpp" PROPERTIES OBJECT_DEPENDS "${files}")            # another program: another guest
endif()
