# The programs that the tests need as translations. Each guest collects them with make_<x>.cpp when the tests are built (cmake/NueVuGuest.cmake). Those with very many programs are spread over several files, and compiled
# with less effort: what they do is compared, not how fast.
if(TARGET nue_test_ps2_vu_records)
    set(records nue_test_ps2_vu_records)
endif()

# The interpreter's tests with their translations
nue_vu_guest(vu_programs MAKER make_programs.cpp)
nue_vu_guest(vu_timing MAKER make_timing.cpp FILES 8 OPTIMISE -O1)
nue_vu_guest(vu_operations MAKER make_operations.cpp FILES 8 OPTIMISE -O1)
nue_vu_guest(vu_records MAKER make_records.cpp LINK ${records} FILES 2)
nue_vu_guest(vu_transform MAKER make_transform.cpp)
nue_vu_guest(vu_unit MAKER make_unit.cpp)
set(NUE_TEST_LINK_programs nue_vu_guest_vu_programs)
set(NUE_TEST_LINK_timing nue_vu_guest_vu_timing)
set(NUE_TEST_LINK_operations nue_vu_guest_vu_operations)
set(NUE_TEST_LINK_records nue_vu_guest_vu_records ${records})
set(NUE_TEST_LINK_transform nue_vu_guest_vu_transform)
set(NUE_TEST_LINK_unit nue_vu_guest_vu_unit)

# This module's own
nue_vu_guest(vu_paths MAKER make_paths.cpp)
nue_vu_guest(vu_random MAKER make_random.cpp FILES 8 OPTIMISE -O1)
nue_vu_guest(vu_random_tight MAKER make_random_tight.cpp FILES 4 OPTIMISE -O1)
set(NUE_TEST_LINK_paths nue_vu_guest_vu_paths)
set(NUE_TEST_LINK_random nue_vu_guest_vu_random nue_vu_guest_vu_random_tight)
