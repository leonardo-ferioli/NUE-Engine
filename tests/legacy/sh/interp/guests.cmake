# The guests of these tests. Most were made and translated for the tests of legacy_sh (tests/legacy/sh/guests*.cmake), which are always there with the module that this one depends on; make_single.cpp adds what those do not have.
nue_sh_guest(interp_jumps_sh2 MAKER make_single.cpp FILES 2 LINK nue_sh_pipeline_headers)
nue_sh_guest(interp_jumps_sh4 FROM interp_jumps_sh2 FILES 2 LINK nue_sh_pipeline_headers)
nue_sh_guest(interp_chance_sh2 FROM interp_jumps_sh2 FILES 2 LINK nue_sh_pipeline_headers)
nue_sh_guest(interp_chance_sh4 FROM interp_jumps_sh2 FILES 2 LINK nue_sh_fpu_headers)
nue_sh_guest(interp_fpu FROM interp_jumps_sh2 FILES 4 LINK nue_sh_fpu_headers)

# The library links the table of the instructions for itself alone; the assembler of the tests needs its headers too.
set(NUE_TEST_LINK_single_sh2 nue_guest_cases_sh2 nue_guest_interp_jumps_sh2 nue_sh_isa)
set(NUE_TEST_LINK_single_sh4 nue_guest_cases_sh4 nue_guest_interp_fpu nue_guest_interp_jumps_sh4 nue_sh_isa)
set(NUE_TEST_LINK_guests_chance nue_guest_interp_chance_sh2 nue_guest_interp_chance_sh4 nue_sh_isa)
foreach(processor sh2 sh4)
    set(NUE_TEST_LINK_guests_${processor} nue_guest_pipeline_${processor} nue_sh_isa)
    set(NUE_TEST_LINK_guests_rows_${processor} nue_guest_cases_${processor} nue_sh_isa)
    set(NUE_TEST_LINK_guests_mixed_${processor} nue_guest_pipeline_${processor} nue_sh_isa)
endforeach()
set(NUE_TEST_LINK_guests_fpu nue_guest_fpu_programs nue_guest_fpu_fast nue_sh_isa)
set(NUE_TEST_LINK_guests_fpu_rows nue_guest_fpu_rows nue_sh_isa)
set(NUE_TEST_LINK_guests_run nue_sh_pipeline_headers nue_sh_isa)
