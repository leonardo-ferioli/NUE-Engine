# The test programs, compiled from C for x86-64 Windows. Needs clang and lld-link, on any host. Sets NUE_XONE_TITLE_DIR; target nue_xone_title.
#   system/   linked with kernel32.dll: runs on Windows          console/   linked with kernelx.dll: for the layer
# With NUE_XONE_RECOMPILER (path of x64recomp.py, which is not part of NUE) also the recompiled C++: NUE_XONE_TITLE_SOURCES, NUE_XONE_TITLE_INCLUDE.
set(NUE_XONE_RECOMPILER "" CACHE FILEPATH "x64recomp.py: builds the test that runs a recompiled program from its entry point (docs/LEGACY_XONE.md)")
find_program(NUE_XONE_CLANG NAMES clang NO_CMAKE_FIND_ROOT_PATH)
find_program(NUE_XONE_LLD NAMES lld-link NO_CMAKE_FIND_ROOT_PATH)
if(NOT NUE_XONE_CLANG OR NOT NUE_XONE_LLD)
    message(STATUS "legacy_xone: clang or lld-link not found, the tests of the loader are left out")
    return()
endif()
set(source "${CMAKE_CURRENT_LIST_DIR}")
set(NUE_XONE_TITLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/title")
file(MAKE_DIRECTORY "${NUE_XONE_TITLE_DIR}/system" "${NUE_XONE_TITLE_DIR}/console")
set(compile "${NUE_XONE_CLANG}" --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fasynchronous-unwind-tables -fno-stack-protector -mno-stack-arg-probe -Wno-everything -c)
set(link "${NUE_XONE_LLD}" /nologo /machine:x64 /nodefaultlib /dynamicbase /subsystem:console)
set(outputs)
foreach(kind system console)
    set(dir "${NUE_XONE_TITLE_DIR}/${kind}")
    if(kind STREQUAL "system")
        set(system_library kernel32.dll)
    else()
        set(system_library kernelx.dll)
    endif()
    file(STRINGS "${source}/imports.h" functions REGEX "^IMPORT")
    set(definition "LIBRARY ${system_library}\nEXPORTS\n")
    foreach(line IN LISTS functions)
        if(line MATCHES "([A-Za-z]+)\\(")
            string(APPEND definition "  ${CMAKE_MATCH_1}\n")
        endif()
    endforeach()
    file(CONFIGURE OUTPUT "${dir}/system.def" CONTENT "${definition}" @ONLY)
    file(CONFIGURE OUTPUT "${dir}/missing.def" CONTENT "LIBRARY absent.dll\nEXPORTS\n  not_there\n" @ONLY)
    set(dependencies "${source}/cxx.cpp" "${source}/thrown.cpp" "${source}/shared.h" "${source}/support.c" "${source}/runtime.def" "${source}/stl.def" "${source}/winrt.def" "${source}/title.c" "${source}/imports.h" "${source}/helper.c" "${source}/helper.def" "${dir}/system.def")
    add_custom_command(OUTPUT "${dir}/title.exe" "${dir}/helper.dll" "${dir}/missing.exe" "${dir}/cxx.exe" "${dir}/thrown.exe"
        COMMAND "${NUE_XONE_LLD}" /lib /nologo /machine:x64 "/def:${source}/runtime.def" "/out:${dir}/runtime.lib"
        COMMAND "${NUE_XONE_LLD}" /lib /nologo /machine:x64 "/def:${source}/stl.def" "/out:${dir}/stl.lib"
        COMMAND "${NUE_XONE_LLD}" /lib /nologo /machine:x64 "/def:${source}/winrt.def" "/out:${dir}/winrt.lib"
        COMMAND "${NUE_XONE_LLD}" /lib /nologo /machine:x64 "/def:${dir}/system.def" "/out:${dir}/system.lib"
        COMMAND "${NUE_XONE_LLD}" /lib /nologo /machine:x64 "/def:${dir}/missing.def" "/out:${dir}/missing.lib"
        COMMAND ${compile} "${source}/helper.c" -o "${dir}/helper.obj"
        COMMAND ${link} /dll /entry:helper_entry "/def:${source}/helper.def" "/out:${dir}/helper.dll" "/implib:${dir}/helper.lib" "${dir}/helper.obj" "${dir}/system.lib"
        COMMAND ${compile} "${source}/title.c" -o "${dir}/title.obj"
        COMMAND ${compile} -DTITLE_MISSING=1 "${source}/title.c" -o "${dir}/missing.obj"
        COMMAND ${link} /entry:title_entry /stack:0x200000 "/out:${dir}/title.exe" "${dir}/title.obj" "${dir}/helper.lib" "${dir}/system.lib"
        COMMAND ${link} /entry:title_entry "/out:${dir}/missing.exe" "${dir}/missing.obj" "${dir}/helper.lib" "${dir}/system.lib" "${dir}/missing.lib"
        COMMAND ${compile} "${source}/support.c" -o "${dir}/support.obj"
        COMMAND ${compile} -std=c++17 -fexceptions -fcxx-exceptions -fms-extensions "${source}/cxx.cpp" -o "${dir}/cxx.obj"
        COMMAND ${link} /entry:cxx_entry "/out:${dir}/cxx.exe" "${dir}/cxx.obj" "${dir}/support.obj" "${dir}/system.lib" "${dir}/runtime.lib"
        COMMAND ${compile} -std=c++17 -fexceptions -fcxx-exceptions -fms-extensions "${source}/thrown.cpp" -o "${dir}/thrown.obj"
        COMMAND ${link} /entry:thrown_entry "/out:${dir}/thrown.exe" "${dir}/thrown.obj" "${dir}/support.obj" "${dir}/system.lib" "${dir}/runtime.lib" "${dir}/stl.lib" "${dir}/winrt.lib"
        DEPENDS ${dependencies} VERBATIM)
    list(APPEND outputs "${dir}/title.exe" "${dir}/helper.dll" "${dir}/missing.exe" "${dir}/cxx.exe" "${dir}/thrown.exe")
endforeach()
if(NUE_XONE_RECOMPILER)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    get_filename_component(recompiler_dir "${NUE_XONE_RECOMPILER}" DIRECTORY)
    set(NUE_XONE_TITLE_INCLUDE "${recompiler_dir}/include" "${NUE_XONE_TITLE_DIR}/code")
    set(NUE_XONE_TITLE_SOURCES "${recompiler_dir}/src/x64_exceptions.cpp")
    foreach(program title.exe helper.dll missing.exe cxx.exe thrown.exe)
        get_filename_component(name "${program}" NAME_WE)
        set(code "${NUE_XONE_TITLE_DIR}/code/${name}_0000.cpp" "${NUE_XONE_TITLE_DIR}/code/${name}_table.cpp")
        add_custom_command(OUTPUT ${code}
            COMMAND "${Python3_EXECUTABLE}" "${NUE_XONE_RECOMPILER}" "${NUE_XONE_TITLE_DIR}/console/${program}" --name "${name}" --out "${NUE_XONE_TITLE_DIR}/code" --jobs 1
            DEPENDS "${NUE_XONE_TITLE_DIR}/console/${program}" "${NUE_XONE_RECOMPILER}" VERBATIM)
        list(APPEND NUE_XONE_TITLE_SOURCES ${code})
    endforeach()
endif()
add_custom_target(nue_xone_title DEPENDS ${outputs})
