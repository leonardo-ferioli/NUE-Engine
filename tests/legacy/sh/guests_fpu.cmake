# The guests of the floating point tests, made by make_fpu.cpp: programs (test_fpu.cpp) and one small function for every instruction and way of translating it (test_fpu_cases.cpp). Their runtime header, fpu_memory.hpp in
# this folder, has generated code check what the tool found out about FPSCR.
add_library(nue_sh_fpu_headers INTERFACE)
target_include_directories(nue_sh_fpu_headers INTERFACE "${CMAKE_CURRENT_LIST_DIR}")
nue_sh_guest(fpu_programs MAKER make_fpu.cpp LINK nue_sh_fpu_headers)
nue_sh_guest(fpu_rows FROM fpu_programs FILES 4 LINK nue_sh_fpu_headers)
set(NUE_TEST_LINK_fpu nue_guest_fpu_programs)
set(NUE_TEST_LINK_fpu_cases nue_guest_fpu_rows)
