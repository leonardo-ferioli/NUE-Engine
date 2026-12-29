// Vertices given by hand: every method that writes a value of the present vertex, by meaning (kVertex3f, kNormal3f, ...) or by attribute number. A form that names fewer
// than four components leaves the others at 0, 0, 1. The vertex is complete when the last word of its position has come.
#include "kelvin/front_end.hpp"

#include <algorithm>

namespace nue::legacy::xbox::gfx {
namespace {

enum class Form : uint8_t { None, Float, Short /* two per word, as they are */, ShortNormal /* two per word, -1 to 1 */, Byte /* four in the word, 0 to 1 */, Fog /* one, to all four */ };
struct Word { Form form; uint8_t attribute, word, words, components; };

constexpr uint32_t kFirst = kVertex3f, kEnd = kAttribute4f + 16 * 16;

struct Entry { uint32_t method; Form form; uint8_t attribute, words, components; };
constexpr Entry kByMeaning[] = {
    {kVertex3f, Form::Float, 0, 3, 3}, {kVertex4f, Form::Float, 0, 4, 4}, {kNormal3f, Form::Float, 2, 3, 3}, {kNormal3s, Form::ShortNormal, 2, 2, 3},
    {kDiffuse4f, Form::Float, 3, 4, 4}, {kDiffuse3f, Form::Float, 3, 3, 3}, {kDiffuse4ub, Form::Byte, 3, 1, 4},
    {kSpecular4f, Form::Float, 4, 4, 4}, {kSpecular3f, Form::Float, 4, 3, 3}, {kSpecular4ub, Form::Byte, 4, 1, 4},
    {kTexCoord0_2f, Form::Float, 9, 2, 2}, {kTexCoord0_2s, Form::Short, 9, 1, 2}, {kTexCoord0_4f, Form::Float, 9, 4, 4}, {kTexCoord0_4s, Form::Short, 9, 2, 4},
    {kTexCoord1_2f, Form::Float, 10, 2, 2}, {kTexCoord1_2s, Form::Short, 10, 1, 2}, {kTexCoord1_4f, Form::Float, 10, 4, 4}, {kTexCoord1_4s, Form::Short, 10, 2, 4},
    {kTexCoord2_2f, Form::Float, 11, 2, 2}, {kTexCoord2_2s, Form::Short, 11, 1, 2}, {kTexCoord2_4f, Form::Float, 11, 4, 4}, {kTexCoord2_4s, Form::Short, 11, 2, 4},
    {kTexCoord3_2f, Form::Float, 12, 2, 2}, {kTexCoord3_2s, Form::Short, 12, 1, 2}, {kTexCoord3_4f, Form::Float, 12, 4, 4}, {kTexCoord3_4s, Form::Short, 12, 2, 4},
    {kFogCoord, Form::Fog, 5, 1, 1}, {kWeight1f, Form::Float, 1, 1, 1}, {kWeight2f, Form::Float, 1, 2, 2}, {kWeight3f, Form::Float, 1, 3, 3}, {kWeight4f, Form::Float, 1, 4, 4},
};
constexpr Entry kByNumber[] = {                                     // of attribute 0; the others follow
    {kAttribute2f, Form::Float, 0, 2, 2}, {kAttribute2s, Form::Short, 0, 1, 2}, {kAttribute4ub, Form::Byte, 0, 1, 4}, {kAttribute4s, Form::Short, 0, 2, 4},
    {kAttribute4f, Form::Float, 0, 4, 4},
};

constexpr std::array<Word, (kEnd - kFirst) / 4> make_words() {
    std::array<Word, (kEnd - kFirst) / 4> table{};
    for (const Entry& e : kByMeaning)
        for (uint8_t n = 0; n < e.words; ++n) table[(e.method - kFirst) / 4 + n] = {e.form, e.attribute, n, e.words, e.components};
    for (const Entry& e : kByNumber)
        for (uint8_t a = 0; a < 16; ++a)
            for (uint8_t n = 0; n < e.words; ++n) table[(e.method - kFirst) / 4 + a * e.words + n] = {e.form, a, n, e.words, e.components};
    return table;
}
constexpr auto kWords = make_words();

float normal(uint32_t half) { return std::max(-1.0f, float(int16_t(half)) / 32767.0f); }

}  // namespace

void FrontEnd::vertex_data(uint32_t method, uint32_t value) {
    const Word w = kWords[(method - kFirst) / 4];
    std::array<float, 4>& a = state_.attribute[w.attribute];
    switch (w.form) {
        case Form::Float: std::memcpy(&a[w.word], &value, 4); break;
        case Form::Short: a[2 * w.word] = float(int16_t(value & 0xFFFF)); a[2 * w.word + 1] = float(int16_t(value >> 16)); break;
        case Form::ShortNormal: a[2 * w.word] = normal(value & 0xFFFF); if (w.word == 0) a[1] = normal(value >> 16); break;
        case Form::Byte: for (unsigned c = 0; c < 4; ++c) a[c] = float(value >> 8 * c & 0xFF) / 255.0f; break;
        case Form::Fog: std::memcpy(&a[0], &value, 4); a[1] = a[2] = a[3] = a[0]; return;
        case Form::None: return;
    }
    for (unsigned c = w.components; c < 4; ++c) a[c] = c == 3 ? 1.0f : 0.0f;
    if (w.attribute == 0 && w.word + 1 == w.words) vertex_done();
}

}  // namespace nue::legacy::xbox::gfx
