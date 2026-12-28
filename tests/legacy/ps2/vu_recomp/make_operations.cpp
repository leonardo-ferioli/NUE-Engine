// Collects the programs of tests/legacy/ps2/vu/test_operations.cpp for the test of the same name here (with_translations.hpp).
#define NUE_VU_COLLECT
#include "with_translations.hpp"

#define main run_tests
#include "../vu/test_operations.cpp"
#undef main

int main(int argc, char** argv) { return vu_test::collect(argc, argv, "vu_operations", 8, "", run_tests); }
