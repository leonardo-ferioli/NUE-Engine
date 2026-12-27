// The failures that are expected, each with its reason. A failure that is not here fails the test, and so does an entry that no longer fails.
#pragma once
#include <cstdint>

namespace nue::legacy::ppc::test {

enum class Why : uint8_t {
    Refused,            // the word has reserved bits set; the recompiler's table has no such instruction
    Status,             // a status bit of FPSCR that an operation of the console sets, and no operation here
};
inline const char* text_of(Why why) {
    switch (why) {
        case Why::Refused: return "a word with reserved bits set, which the recompiler refuses";
        case Why::Status: return "a status bit of FPSCR, which no operation sets here";
    }
    return "";
}
struct KnownFailure { uint32_t at, word; Why why; };                    // `at`: from the start of the routine

}  // namespace nue::legacy::ppc::test
