// Two guests of the emitter's own, for make_guests.cpp and test_guests.cpp.
#pragma once

#include <cstdint>

namespace nue::legacy::sm83::test {

// The guest `multiply` with hooks at its routine and at the head of the loop inside of it: where the labels `mul` and `next` are.
inline constexpr uint16_t kMul = 0x015B, kNext = 0x0161;

// Bank 1 has one routine that is entered at 0150 and at 4150: the same bytes, and other code, since what is relative goes to another place.
inline const char* const kViews = R"(
@0:0100
JP main
@0:0150
main:
LD B,04
again:
DEC B
JR NZ,again
end:
JR end
@1:4150
LD A,41
LD C,A
CP A,42
JR NZ,over
LD C,00
over:
INC C
RET
)";

}  // namespace nue::legacy::sm83::test
