# Small programs in C++, compiled by the clang of the build for a 64-bit ARM processor without a system, linked into a shared library as a module of the console is, recompiled
# and run. The same files compiled for this machine say what has to come out. README.md is in suites/a64.
#
# Linux alone: that is where clang and ld.lld of one release are sure to be found together.
if(NOT TARGET nue_arm_recomp OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    return()
endif()
include("${NUE_ARM_GUEST}/../../suites/a64/suite.cmake")

# A function, so that its names are not those of the file that reads this one.
function(nue_arm_a64_subjects here)
    set(name nue_test_legacy_arm_a64_subjects)
    set(cross "${CMAKE_CXX_COMPILER}" --target=aarch64-none-elf)
    find_program(NUE_ARM_LLD NAMES ld.lld DOC "Tests of the ARM tests: the linker for guests in ELF files")
    set(probe "${CMAKE_CURRENT_BINARY_DIR}/${name}_probe.cpp")
    file(WRITE "${probe}" "#include <arm_neon.h>\nthread_local int v;\nint f() { return v; }\n")
    execute_process(COMMAND ${cross} -std=c++20 -ffreestanding -fPIC -c -o "${probe}.o" "${probe}" RESULT_VARIABLE failed OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if(NOT NUE_ARM_LLD OR failed)
        message(STATUS "ARM consoles: no compiled subjects for the 64-bit recompiler: ld.lld is ${NUE_ARM_LLD}; clang for aarch64-none-elf: ${said}")
        return()
    endif()

    set(subjects integers wide switches numbers loops vectors hashes exclusives atomics locals_of_threads classes exceptions calls programs)
    set(shared "${here}/subjects/subject.hpp" "${here}/subjects/atomics.inc")
    set(sources "")
    foreach(subject IN LISTS subjects)
        list(APPEND sources "${here}/subjects/${subject}.cpp")
    endforeach()
    # a * b + c is two operations unless it says otherwise, and a square root asks for no errno: on both sides.
    set(both -ffp-contract=off -fno-math-errno)
    set_source_files_properties(${sources} PROPERTIES COMPILE_OPTIONS "${both}")

    add_library(${name}_here STATIC "${here}/elf.cpp" "${here}/process.cpp" "${here}/imports.cpp" ${sources})
    nue_arm_options(${name}_here)
    target_include_directories(${name}_here PUBLIC "${NUE_ARM_SOURCE_ROOT}/tests/legacy/arm")
    target_link_libraries(${name}_here PUBLIC nue_legacy_arm_a64 nue_arm_tools)
    add_executable(${name}_make "${here}/guest.cpp")
    nue_arm_options(${name}_make)
    target_link_libraries(${name}_make PRIVATE ${name}_here)

    # What the guest needs to throw, all of it guest code: LLVM's unwinder as it is, and the functions and types that a C++ compiler asks for (abi/).
    set(unwind "${here}/third_party/libunwind")
    set(unwind_flags -fno-exceptions -fno-rtti -D_LIBUNWIND_USE_DLADDR=0 -D_LIBUNWIND_HAS_NO_THREADS -D_LIBUNWIND_IS_NATIVE_ONLY -D_LIBUNWIND_REMEMBER_STACK_ALLOC
        -D_LIBUNWIND_DISABLE_VISIBILITY_ANNOTATIONS -DNDEBUG -w)
    file(GLOB unwind_shared CONFIGURE_DEPENDS "${unwind}/src/*.h*" "${unwind}/include/*.h" "${unwind}/include/mach-o/*.h" "${here}/abi/*.hpp" "${here}/system/*.h")

    foreach(goal O0 O2 Oz)
        set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}_${goal}.guest")
        file(MAKE_DIRECTORY "${folder}/code")
        set(objects "")
        foreach(subject IN LISTS subjects)
            set(processor armv8-a+crc+crypto)                                       # a Cortex-A57
            if(subject STREQUAL "exclusives")
                set(processor armv8-a)
            elseif(subject STREQUAL "atomics")
                set(processor armv8.1-a)
            endif()
            set(throws -fno-exceptions -fno-rtti)
            if(subject STREQUAL "exceptions")
                set(throws -fexceptions -frtti)
            endif()
            add_custom_command(OUTPUT "${folder}/${subject}.o"
                COMMAND ${cross} -${goal} -std=c++20 -Wall -Wextra -march=${processor} -mno-outline-atomics -DSUBJECT_GUEST=1 ${both} -ffreestanding -fPIC -fvisibility=hidden
                    ${throws} -fuse-cxa-atexit -funwind-tables -c -o "${folder}/${subject}.o" "${here}/subjects/${subject}.cpp"
                DEPENDS "${here}/subjects/${subject}.cpp" ${shared} COMMENT "${name}: ${subject} for ARM, ${goal}" VERBATIM)
            list(APPEND objects "${folder}/${subject}.o")
        endforeach()
        foreach(file libunwind.cpp UnwindLevel1.c UnwindRegistersRestore.S UnwindRegistersSave.S type_info.cpp exceptions.cpp)
            set(object "${folder}/system_${file}.o")
            set(source "${unwind}/src/${file}")
            set(how -std=c++20 ${unwind_flags})
            if(file MATCHES "\\.c$")
                set(how -x c -std=c11 ${unwind_flags})                               # this clang is the one for C++
            elseif(file MATCHES "\\.S$")
                set(how ${unwind_flags})
            elseif(EXISTS "${here}/abi/${file}")
                set(source "${here}/abi/${file}")
                set(how -std=c++20 -Wall -Wextra -fexceptions -frtti)
            endif()
            add_custom_command(OUTPUT "${object}"
                COMMAND ${cross} -${goal} -march=armv8-a ${both} -ffreestanding -fPIC -fvisibility=hidden -fuse-cxa-atexit -funwind-tables -I "${here}/system" -I "${unwind}/include"
                    -I "${unwind}/src" ${how} -c -o "${object}" "${source}"
                DEPENDS "${source}" ${unwind_shared} COMMENT "${name}: ${file} for ARM, ${goal}" VERBATIM)
            list(APPEND objects "${object}")
        endforeach()
        set(library "${folder}/subjects.so")
        add_custom_command(OUTPUT "${library}" COMMAND "${NUE_ARM_LLD}" -shared --eh-frame-hdr -o "${library}" ${objects} DEPENDS ${objects} COMMENT "${name}: linking ${goal}" VERBATIM)

        file(CONFIGURE OUTPUT "${folder}/subjects.toml" CONTENT "program = \"subjects\"\nout = \"code\"\nfiles = 2\n" @ONLY)
        set(code "${folder}/code/subjects.module.cpp" "${folder}/code/subjects.0.cpp" "${folder}/code/subjects.1.cpp")
        set(headers "${folder}/code/subjects.h" "${folder}/code/subjects_config.h")
        add_custom_command(OUTPUT ${code} ${headers}
            COMMAND ${name}_make "${library}" "${folder}"
            COMMAND nue_arm_recomp "${folder}/subjects.toml"
            COMMAND ${CMAKE_COMMAND} -E touch ${code} ${headers}                    # the recompiler leaves unchanged files alone
            DEPENDS ${name}_make nue_arm_recomp "${library}" "${folder}/subjects.toml" COMMENT "${name}: recompiling ${goal}" VERBATIM)
        nue_arm_a64_suite_code(${name}_${goal}_code ${code} ${headers})
        nue_arm_a64_suite_program(${name}_${goal} SOURCES "${here}/run.cpp" CODE ${name}_${goal}_code INCLUDE "${folder}/code" LINK ${name}_here)
        add_dependencies(${name}_${goal} ${name}_${goal}_code)
        nue_arm_a64_suite_test(${name}_${goal} ${name}_${goal} ARGUMENTS "${library}")
    endforeach()
endfunction()
nue_arm_a64_subjects("${NUE_ARM_GUEST}")
