// Writes the programs of random_programs.hpp for test_random.cpp: vu_random. With few states, for programs like these have more of them than any that a person writes.
#include "random_maker.hpp"

int main(int argc, char** argv) { return vu_test::make_random(argc, argv, "vu_random", 8, "states = 4\n"); }
