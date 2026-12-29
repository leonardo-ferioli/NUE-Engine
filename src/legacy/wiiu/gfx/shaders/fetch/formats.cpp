// The formats of vertex data. The first component is in the lowest bits, also in 10_10_10_2, whose name says the opposite: its fourth component has the two highest bits, as in
// 2_10_10_10 (decaf-emu, Cemu and the port of Tekken Tag Tournament 2 agree on it).
#include "shaders/fetch/formats.hpp"

#include <iterator>

namespace nue::legacy::wiiu::latte {

using F = VertexFormat;

static constexpr F packed(uint8_t bytes, std::array<uint8_t, 4> widths, bool is_float = false) {
    F f;
    f.bytes = bytes; f.element = uint8_t(bytes * 8); f.is_float = is_float;
    uint8_t at = 0;
    for (uint32_t i = 0; i < 4 && widths[i]; ++i) { f.fields[i] = {0, at, widths[i]}; at = uint8_t(at + widths[i]); ++f.components; }
    return f;
}
static constexpr F even(uint8_t width, uint8_t count, bool is_float = false) {
    F f;
    f.bytes = uint8_t(width / 8 * count); f.element = width; f.components = count; f.is_float = is_float;
    for (uint8_t i = 0; i < count; ++i) f.fields[i] = {uint8_t(i * width / 32), uint8_t(i * width % 32), width};
    return f;
}

static constexpr std::array<F, 64> kFormats = [] {
    std::array<F, 64> t{};
    t[1] = even(8, 1);                              // 8
    t[2] = packed(1, {4, 4});                       // 4_4
    t[5] = even(16, 1);                             // 16
    t[6] = even(16, 1, true);                       // 16_FLOAT
    t[7] = even(8, 2);                              // 8_8
    t[8] = packed(2, {5, 6, 5});                    // 5_6_5
    t[10] = packed(2, {5, 5, 5, 1});                // 1_5_5_5
    t[11] = packed(2, {4, 4, 4, 4});                // 4_4_4_4
    t[13] = even(32, 1);                            // 32
    t[14] = even(32, 1, true);                      // 32_FLOAT
    t[15] = even(16, 2);                            // 16_16
    t[16] = even(16, 2, true);                      // 16_16_FLOAT
    t[21] = packed(4, {11, 11, 10});                // 10_11_11
    t[22] = packed(4, {11, 11, 10}, true);          // 10_11_11_FLOAT
    t[23] = packed(4, {10, 11, 11});                // 11_11_10
    t[24] = packed(4, {10, 11, 11}, true);          // 11_11_10_FLOAT
    t[25] = packed(4, {10, 10, 10, 2});             // 2_10_10_10
    t[26] = even(8, 4);                             // 8_8_8_8
    t[27] = packed(4, {10, 10, 10, 2});             // 10_10_10_2
    t[29] = even(32, 2);                            // 32_32
    t[30] = even(32, 2, true);                      // 32_32_FLOAT
    t[31] = even(16, 4);                            // 16_16_16_16
    t[32] = even(16, 4, true);                      // 16_16_16_16_FLOAT
    t[34] = even(32, 4);                            // 32_32_32_32
    t[35] = even(32, 4, true);                      // 32_32_32_32_FLOAT
    t[44] = even(8, 3);                             // 8_8_8
    t[45] = even(16, 3);                            // 16_16_16
    t[46] = even(16, 3, true);                      // 16_16_16_FLOAT
    t[47] = even(32, 3);                            // 32_32_32
    t[48] = even(32, 3, true);                      // 32_32_32_FLOAT
    return t;
}();

const VertexFormat* vertex_format(uint32_t data_format) { return data_format < kFormats.size() && kFormats[data_format].bytes ? &kFormats[data_format] : nullptr; }

const AttributeType* attribute_type(uint32_t format) {
    static constexpr AttributeType kTypes[] = {
        {1, 1, 0},   {2, 1, 0},   {5, 2, 1},   {6, 2, 1},   {7, 2, 0},   {13, 4, 2},  {14, 4, 2},  {15, 4, 1},  {16, 4, 1},  {22, 4, 2},
        {26, 4, 0},  {27, 4, 2},  {29, 8, 2},  {30, 8, 2},  {31, 8, 1},  {32, 8, 1},  {47, 12, 2}, {48, 12, 2}, {34, 16, 2}, {35, 16, 2},
    };
    const uint32_t type = format & 0x1F;
    return type < std::size(kTypes) ? &kTypes[type] : nullptr;
}

}  // namespace nue::legacy::wiiu::latte
