// Who sees the nine banks of video memory of the Nintendo DS: the rule of the registers VRAMCNT_A to VRAMCNT_I as a function of their nine bytes. The bridge makes the
// address maps of both processors with it, the video unit the views of its engines: the rule exists once.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace nue::legacy::nds {

inline constexpr uint32_t kBanks = 9;
inline constexpr std::array<uint32_t, kBanks> kBankBytes = {0x20000, 0x20000, 0x20000, 0x20000, 0x10000, 0x4000, 0x4000, 0x8000, 0x4000};          // A to I
inline constexpr std::array<uint32_t, kBanks> kBankLcdc = {0x00000, 0x20000, 0x40000, 0x60000, 0x80000, 0x90000, 0x94000, 0x98000, 0xA0000};      // from 0x06800000

enum class Seen : uint8_t {             // as what a bank is seen, and what `at` counts from
    Lcdc,                               // 0x06800000, by the ARM9
    MainBackground,                     // 0x06000000, engine A
    SubBackground,                      // 0x06200000, engine B
    MainObjects,                        // 0x06400000
    SubObjects,                         // 0x06600000
    Arm7,                               // 0x06000000 of the ARM7
    Texture,                            // the 512 KiB of texture memory, no address
    TexturePalette,                     // 96 KiB, no address
    MainBackgroundPalettes,             // 32 KiB, four slots
    MainObjectPalette,                  // 8 KiB used
    SubBackgroundPalettes, SubObjectPalette,
};
struct BankRange { uint8_t bank; Seen seen; uint32_t at, bank_offset, bytes; };

// `registers`: the bytes of A to I. Several ranges can lie over each other: a read gets the OR of them, a write goes to all.
inline std::vector<BankRange> bank_ranges(const std::array<uint8_t, kBanks>& registers) {
    std::vector<BankRange> out;
    const auto add = [&](uint32_t bank, Seen seen, uint32_t at) { out.push_back({uint8_t(bank), seen, at, 0, kBankBytes[bank]}); };
    for (uint32_t b = 0; b < kBanks; ++b) {
        const uint8_t r = registers[b];
        if (!(r & 0x80)) continue;
        const uint32_t use = r & (b < 2 || b > 6 ? 3u : 7u), offset = r >> 3 & 3;
        if (use == 0) { add(b, Seen::Lcdc, kBankLcdc[b]); continue; }
        switch (b) {
            case 0: case 1: case 2: case 3:
                if (use == 1) add(b, Seen::MainBackground, 0x20000 * offset);
                else if (use == 3) add(b, Seen::Texture, 0x20000 * offset);
                else if (use == 2) add(b, b < 2 ? Seen::MainObjects : Seen::Arm7, 0x20000 * (offset & 1));
                else if (use == 4) add(b, b == 2 ? Seen::SubBackground : Seen::SubObjects, 0);
                break;
            case 4:
                if (use == 1) add(b, Seen::MainBackground, 0);
                else if (use == 2) add(b, Seen::MainObjects, 0);
                else if (use == 3) add(b, Seen::TexturePalette, 0);
                else if (use == 4) add(b, Seen::MainBackgroundPalettes, 0);
                break;
            case 5: case 6: {
                const uint32_t place = 0x4000 * (offset & 1) + 0x10000 * (offset >> 1);
                if (use == 1 || use == 2) {
                    const Seen seen = use == 1 ? Seen::MainBackground : Seen::MainObjects;
                    add(b, seen, place);
                    add(b, seen, place + 0x8000);                                                   // seen twice
                } else if (use == 3) add(b, Seen::TexturePalette, 0x4000 * ((offset & 1) + (offset & 2) * 2));
                else if (use == 4) add(b, Seen::MainBackgroundPalettes, 0x4000 * (offset & 1));
                else if (use == 5) add(b, Seen::MainObjectPalette, 0);
                break;
            }
            case 7:
                if (use == 1) { add(b, Seen::SubBackground, 0); add(b, Seen::SubBackground, 0x10000); }
                else if (use == 2) add(b, Seen::SubBackgroundPalettes, 0);
                break;
            default:
                if (use == 1) { add(b, Seen::SubBackground, 0x8000); add(b, Seen::SubBackground, 0x18000); }
                else if (use == 2) add(b, Seen::SubObjects, 0);
                else add(b, Seen::SubObjectPalette, 0);
                break;
        }
    }
    return out;
}

}  // namespace nue::legacy::nds
