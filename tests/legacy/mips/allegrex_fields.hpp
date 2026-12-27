// The bit fields that test_allegrex takes out and puts in, for the maker of its guest and for the test.
#pragma once

#include <string>

namespace allegrex_guest {

struct Field {
    unsigned lsb, size;
    std::string name() const { return "_" + std::to_string(lsb) + "_" + std::to_string(size); }
};
inline constexpr Field kFields[] = {{0, 1}, {0, 8}, {0, 31}, {0, 32}, {1, 31}, {4, 12}, {7, 1}, {15, 2}, {16, 16}, {23, 8}, {31, 1}, {24, 16}, {31, 32}};       // the last two go over the top

}  // namespace allegrex_guest
