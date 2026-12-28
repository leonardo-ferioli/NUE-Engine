// Collects the programs of tests/legacy/ps2/vu/test_unit.cpp for the test of the same name here (with_translations.hpp).
#define NUE_VU_COLLECT
#include "with_translations.hpp"
#include "unit_cases.hpp"

#define main run_tests
#include "../vu/test_unit.cpp"
#undef main

int main(int argc, char** argv) { return vu_test::collect(argc, argv, "vu_unit", 1, "", run_tests); }
