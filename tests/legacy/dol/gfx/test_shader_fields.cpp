// Could the random tests of the pixel shader see a mistake? For each field of the registers: a shader made with one bit of it turned has to differ from the reference,
// which reads the registers as they were. A field that never shows here is one that the other tests would let pass.
#include "test_shader_reference.hpp"

#include <iterator>

using namespace kit;

namespace {

struct Field { const char* name; uint32_t reg, at, count; };
constexpr Field kFields[] = {
    {"stages", 0x00, 10, 2},           {"indirect stages", 0x00, 16, 2},  {"coordinates", 0x00, 0, 3},
    {"colour a", 0xC0, 12, 4},         {"colour b", 0xC0, 8, 4},          {"colour c", 0xC0, 4, 4},        {"colour d", 0xC0, 0, 4},         {"colour bias", 0xC0, 16, 2},
    {"colour op", 0xC0, 18, 1},        {"colour clamp", 0xC0, 19, 1},     {"colour scale", 0xC0, 20, 2},   {"colour target", 0xC0, 22, 2},
    {"alpha a", 0xC1, 13, 3},          {"alpha b", 0xC1, 10, 3},          {"alpha c", 0xC1, 7, 3},         {"alpha d", 0xC1, 4, 3},          {"alpha bias", 0xC1, 16, 2},
    {"alpha op", 0xC1, 18, 1},         {"alpha clamp", 0xC1, 19, 1},      {"alpha scale", 0xC1, 20, 2},    {"alpha target", 0xC1, 22, 2},
    {"swap of the raster", 0xC1, 0, 2}, {"swap of the texel", 0xC1, 2, 2}, {"swap table", 0xF6, 0, 4},      {"swap table", 0xF7, 0, 4},
    {"colour constant", 0xF6, 4, 5},   {"alpha constant", 0xF6, 9, 5},    {"second stage's constants", 0xF6, 14, 10},
    {"map", 0x28, 0, 3},               {"coordinate", 0x28, 3, 3},        {"texture on", 0x28, 6, 1},      {"channel", 0x28, 7, 3},          {"second stage's order", 0x28, 12, 10},
    {"look-up", 0x10, 0, 2},           {"format", 0x10, 2, 2},            {"bias of the offset", 0x10, 4, 3}, {"bump alpha", 0x10, 7, 2},     {"matrix", 0x10, 9, 2},
    {"kind of matrix", 0x10, 11, 2},   {"wrap s", 0x10, 13, 3},           {"wrap t", 0x10, 16, 3},         {"add the one before", 0x11, 20, 1},
    {"look-up's map", 0x27, 0, 3},     {"look-up's coordinate", 0x27, 3, 3}, {"look-up's scale", 0x25, 0, 8}, {"second look-up", 0x27, 6, 6},
    {"alpha test 0", 0xF3, 16, 3},     {"alpha test 1", 0xF3, 19, 3},     {"alpha test's logic", 0xF3, 22, 2}, {"references", 0xF3, 0, 16},
    {"dither", 0x41, 2, 1},            {"pixel format", 0x43, 0, 1},      {"fog projection", 0xF1, 20, 1}, {"fog type", 0xF1, 21, 3},        {"fog range", 0xE8, 10, 1},
    {"Z texture's type", 0xF5, 0, 2},  {"Z texture's operation", 0xF5, 2, 2}, {"Z texture's bias", 0xF4, 0, 24},
    {"matrix numbers", 0x06, 0, 22},   {"matrix scale", 0x07, 22, 2},     {"texels to 1", 0x30, 0, 10},
};

// Everything on at once
State random_state(Random& r) {
    State s = plain_state();
    reference::random_sizes(r, s);
    reference::random_stages(r, s, 1 + r.below(3), 1 + r.below(8));
    reference::random_indirect(r, s);
    s.bp[0xF3] = r.next() & 0xFFFFFF;
    if (r.chance(50)) put(s.bp[0xF3], 16, 6, 0x3F);                 // half of them without the test, for something to be left
    put(s.bp[0x41], 2, 1, r.below(2));
    s.bp[0x43] = r.below(2);
    if (r.chance(50)) {
        const auto twenty = [](float v) { return bits_of(v) >> 12 & 0x7FFFF; };
        s.bp[0xEE] = twenty(r.real(0.2f, 0.8f));
        s.bp[0xEF] = 0x800000 + r.below(0x700000);
        s.bp[0xF0] = 1;
        s.bp[0xF1] = twenty(r.real(0, 0.3f)) | r.below(2) << 20 | (2 + r.below(6)) << 21;
        s.bp[0xF2] = r.next() & 0xFFFFFF;
        s.bp[0xE8] = (342 + r.below(640)) | r.below(2) << 10;
        for (uint32_t n = 0; n < 5; ++n) s.bp[0xE9 + n] = (64 + r.below(100)) | (64 + r.below(100)) << 12;
    }
    if (r.chance(50)) s.bp[0xF5] = r.below(3) | (1 + r.below(2)) << 2, s.bp[0xF4] = r.next() & 0xFFFFFF;
    // What needs many settings at once hardly ever comes about by chance: some states show a texel as it is, moved by an indirect texture, behind a test with one reference
    if (r.chance(40)) {
        const uint32_t lookups = 1 + r.below(4);
        put(s.bp[0x00], 10, 4, 0);
        put(s.bp[0x00], 16, 3, lookups);
        s.bp[0xC0] = 8 | 15 << 4 | 15 << 8 | 15 << 12 | 1 << 19;
        s.bp[0xC1] = 4 << 4 | 7 << 7 | 7 << 10 | 7 << 13 | 1 << 19;
        put(s.bp[0x28], 6, 1, 1);
        put(s.bp[0x10], 0, 2, r.below(lookups));
        put(s.bp[0x10], 9, 2, r.chance(70) ? 1 : 2 + r.below(2));
        put(s.bp[0x10], 11, 2, r.chance(70) ? 0 : 1 + r.below(2));
        s.bp[0xF3] = (r.next() & 0xFFFF) | (r.chance(50) ? 7 : 1 + r.below(6)) << 16 | 7 << 19;
    }
    return s;
}
bool agrees(const State& s, const reference::Pixel& want, const PixelResult& got) {
    if (!reference::shows(s, want, got, want.fogged ? 1 : 0)) return false;
    return got.gone || got.depth == -1 || double(got.depth) * 16777216.0 == double(want.z);
}

}  // namespace

TEST_CASE(every_field_shows) {
    Random r(17);
    for (const Field& f : kFields) {
        // The colour constant shows in one state of a hundred: states are made until there is enough of them, and a field that nobody sees ends at the limit
        int seen = 0, wrong = 0, states = 0;
        for (; states < 100 || (seen < 10 && states < 5000); ++states) {
            const State s = random_state(r);
            State other = s;
            other.bp[f.reg] ^= 1u << (f.at + r.below(f.count));
            const PixelInput in = reference::random_input(r);
            const reference::Pixel want = reference::console_pixel(s, in, scattered);
            const PixelResult right = run_pixel(s, in, scattered), turned = run_pixel(other, in, scattered);
            CHECK(turned.ok);
            seen += !agrees(s, want, turned);
            if (!agrees(s, want, right) && wrong++ < 2) reference::tell(f.name, s, want, right);
        }
        CHECK_EQ(wrong, 0);
        CHECK(seen >= 10);
        if (seen < 10) std::printf("  %s (0x%02X): seen %d times in %d\n", f.name, f.reg, seen, states);
    }
}

TEST_MAIN_BEGIN
    RUN(every_field_shows);
TEST_MAIN_END
