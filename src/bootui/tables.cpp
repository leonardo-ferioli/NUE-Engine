#include "tables.hpp"

#include "canvas.hpp"

namespace nue::bootui {

namespace {
#include "bootui_tables.inc"

const uint8_t kMiddleDot[7] = {0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00};
}  // namespace

const Palette& palette() {
    static const Palette p = {kBg, kPanel, kLine, kDim, kMute, kSoft, kInk, kAmber, kHot, 0x0e0d0cffu, 0x211f1bffu, 0xffd596ffu};
    return p;
}

const uint8_t* glyph_rows(uint8_t letter) {
    if (letter < 64) return kGlyphs[letter];
    return letter == kLetterMiddleDot ? kMiddleDot : kGlyphMissing;
}

const Logo& logo() {
    static const Logo l = {kLogoRuns, kLogoRunCount, kLogoCols, kLogoRows, kLogoEvery};
    return l;
}

}  // namespace nue::bootui
