// Which share of its own colour a pixel keeps, and which it takes from the one under it.
#include "effects.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {
namespace {

constexpr std::array<Weights, 64> own_alpha() {
    std::array<Weights, 64> table{};
    for (uint32_t alpha = 1; alpha < 32; ++alpha) {
        const uint32_t sixteenths = std::min(alpha, 16u);
        table[alpha] = {uint8_t(sixteenths * 2), uint8_t(32 - sixteenths * 2), 0};                                  // a bitmap object: 1 to 16
        table[32 + alpha] = {uint8_t(alpha + 1), uint8_t(31 - alpha), 0};                                           // the 3D picture: 31 covers
    }
    return table;
}

}  // namespace

constinit const std::array<Weights, 64> EffectTables::kOwnAlpha = own_alpha();

// Pixels that blend by themselves do so whatever the effect is, and where a window forbids effects as well; when what lies under them is no second target they are pixels
// like the others.
EffectTables::EffectTables(const Composition& c) {
    const uint32_t eva = std::min(c.eva, 16u), evb = std::min(c.evb, 16u), evy = std::min(c.evy, 16u);
    const Weights both{uint8_t(eva * 2), uint8_t(evb * 2), 0};
    for (uint32_t i = 0; i < plain.size(); ++i) {
        const bool wants = i & 8, second = i & 16, allowed = i & 32, first = (c.first & 0x3F) >> (i & 7) & 1;
        if (wants && second) plain[i] = both;
        else if (!allowed || !first) plain[i] = {};
        else if ((c.effect & 3) == 1) plain[i] = second ? both : Weights{};
        else if ((c.effect & 3) == 2) plain[i] = {uint8_t(32 - evy * 2), 0, uint8_t(evy * 2)};
        else if ((c.effect & 3) == 3) plain[i] = {uint8_t(32 - evy * 2), 0, 0};
        else plain[i] = {};
    }
}

}  // namespace nue::legacy::tile2d
