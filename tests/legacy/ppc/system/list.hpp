// What the guest of the system tests is made of, for the program that writes it and for the one that runs it.
#pragma once
#include <cstdint>

namespace nue::legacy::ppc::test {

// Special registers that are a number of 32 bits: DEC, SRR0-1, VRSAVE, SPRG0-3, EAR, the time base for writing, PVR, a BAT, both sets of GQRs, HID2, WPAR, DMAL, a counter,
// HID0, L2CR.
inline constexpr uint32_t kSpecial[] = {22, 26, 27, 256, 272, 273, 274, 275, 282, 284, 285, 287, 528, 896, 897, 898, 899, 900, 901, 902, 903, 912, 913, 914, 915, 916, 917, 918, 919, 920, 921, 923,
    936, 1008, 1017};
inline constexpr int32_t kTrapImmediates[] = {0, 7, -5, -0x8000};

}  // namespace nue::legacy::ppc::test
