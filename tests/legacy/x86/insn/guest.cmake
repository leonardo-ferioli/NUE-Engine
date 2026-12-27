# Every instruction against a real processor.
#
#   nue_x86_insn_driver                         enumerates the encodings, has the recompiler translate them, and writes <suite>.vec
#   nue_x86_insn_oracle                         a 32-bit program without a C library that runs the same bytes on the processor of this machine
#   nue_test_legacy_x86_insn_<suite>            runs the recompiled ones and compares: integer string x87 mmx sse sequences
#
# The oracle needs a host that runs 32-bit x86 programs, and lld. Without it the answers of another machine do: the folder in NUE_X86_EXPECTED, with the files
# <suite>.expected that a run on x86-64 leaves in its build folder.
set(insn "${NUE_X86_GUEST_FOLDER}")
set(insn_files 8)

add_executable(nue_x86_insn_driver "${insn}/driver.cpp" "${insn}/describe.cpp" "${insn}/sweep.cpp" "${insn}/extra.cpp" "${insn}/sequences.cpp" "${insn}/control.cpp" "${insn}/x87_sequences.cpp"
    "${insn}/media_sequences.cpp")
nue_x86_options(nue_x86_insn_driver)
target_compile_definitions(nue_x86_insn_driver PRIVATE NUE_X86_INSN_FILES=${insn_files})
target_include_directories(nue_x86_insn_driver PRIVATE "${insn}" "${NUE_X86_SOURCE_ROOT}/tests")
target_link_libraries(nue_x86_insn_driver PRIVATE nue_x86_tools nue_x86_assembler)

add_library(nue_x86_insn_run OBJECT "${insn}/run.cpp" "${insn}/compare.cpp")
nue_x86_options(nue_x86_insn_run)
target_include_directories(nue_x86_insn_run PRIVATE "${insn}")
target_link_libraries(nue_x86_insn_run PRIVATE nue_legacy_x86)

# ---- the oracle, by the compiler of the build for another target. It is built and started once here: a system may have no 32-bit half.
set(insn_oracle "")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$" AND CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$" AND NOT CMAKE_CROSSCOMPILING)
    set(oracle_flags -std=c++20 -O2 -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector -fno-asynchronous-unwind-tables -fno-threadsafe-statics -Wall -Wextra -nostdlib -fuse-ld=lld)
    if(WIN32)
        set(oracle_system windows)
        list(PREPEND oracle_flags --target=i686-pc-windows-msvc -mno-stack-arg-probe)
        set(oracle_link -lkernel32 -Wl,/entry:begin,/subsystem:console,/fixed,/base:0x400000)
    else()
        set(oracle_system linux)
        list(PREPEND oracle_flags --target=i686-linux-gnu -fno-pic -static)
        set(oracle_link "")
    endif()
    set(oracle_sources "${insn}/oracle/main.cpp" "${insn}/oracle/enter.cpp" "${insn}/oracle/${oracle_system}.cpp")
    set(oracle_command "${CMAKE_CXX_COMPILER}" ${oracle_flags} ${oracle_sources} ${oracle_link} -o)
    set(oracle_probe "${CMAKE_CURRENT_BINARY_DIR}/nue_x86_insn_probe${CMAKE_EXECUTABLE_SUFFIX}")
    execute_process(COMMAND ${oracle_command} "${oracle_probe}" RESULT_VARIABLE built OUTPUT_VARIABLE said ERROR_VARIABLE said)
    set(started none)
    if(built EQUAL 0)
        execute_process(COMMAND "${oracle_probe}" RESULT_VARIABLE started OUTPUT_QUIET ERROR_QUIET)
    endif()
    if(started EQUAL 2)                                                         # it wants two files
        set(insn_oracle "${CMAKE_CURRENT_BINARY_DIR}/insn/oracle${CMAKE_EXECUTABLE_SUFFIX}")           # not the name of the target
        add_custom_command(OUTPUT "${insn_oracle}" COMMAND ${oracle_command} "${insn_oracle}"
            DEPENDS ${oracle_sources} "${insn}/oracle/oracle.hpp" "${insn}/input.hpp" "${insn}/record.hpp" COMMENT "nue_x86_insn_oracle: a 32-bit program" VERBATIM)
        add_custom_target(nue_x86_insn_oracle DEPENDS "${insn_oracle}")
    else()
        message(WARNING "legacy_x86: no 32-bit program can be built and started here (compiler ${built}, program ${started}), so the instructions are not compared with the processor\n${said}")
    endif()
endif()

include("${insn}/suites/suites.cmake")

foreach(suite integer string x87 mmx sse sequences)
    set(name nue_test_legacy_x86_insn_${suite})
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/insn/${suite}")
    set(generated "")
    foreach(pass whole live)
        list(APPEND generated "${folder}/${pass}/${pass}.module.cpp")
        math(EXPR last "${insn_files} - 1")
        foreach(n RANGE ${last})
            list(APPEND generated "${folder}/${pass}/${pass}.${n}.cpp")
        endforeach()
    endforeach()
    add_custom_command(OUTPUT ${generated} "${folder}/${suite}.vec"
        COMMAND nue_x86_insn_driver ${suite} "${folder}"
        COMMAND ${CMAKE_COMMAND} -E touch ${generated}
        DEPENDS nue_x86_insn_driver COMMENT "${name}: every case through the recompiler" VERBATIM)
    add_executable(${name} $<TARGET_OBJECTS:nue_x86_insn_run> ${generated})
    nue_x86_options(${name})
    target_link_libraries(${name} PRIVATE nue_legacy_x86)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-Wno-unused;-Wno-unused-value;-Wno-parentheses-equality;-Wno-self-assign;-Wno-tautological-compare")
    if(insn_oracle)
        add_dependencies(${name} nue_x86_insn_oracle)
    endif()
    add_test(NAME ${name} COMMAND ${name} ${suite} "${folder}" ${insn_oracle})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
