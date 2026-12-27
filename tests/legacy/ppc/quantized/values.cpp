// Every type with each of the 64 scales, one value and two, at every distance from a boundary, in each rounding mode with and without FPSCR[NI], against model.hpp.
#include "quantized/harness.hpp"

namespace nue::legacy::ppc::test {
namespace {
constexpr uint32_t kAt = 0x200;

std::string describe(const char* what, uint32_t type, uint32_t scale, int w, uint32_t gqr) {
    return std::string(what) + " type " + std::to_string(type) + " scale " + std::to_string(signed_scale(scale)) + " w " + std::to_string(w) + " gqr" + std::to_string(gqr);
}

void load_one(uint32_t type, uint32_t scale, int w, uint32_t raw0, uint32_t raw1) {
    static uint32_t turn;
    Machine& m = machine();
    const uint32_t gqr = turn % 8, place = kAt + turn / 8 % 8, bytes = value_bytes(type);
    ++turn;
    ppc_write_fpscr(m.ctx, turn % 7 & 7, ~0u);
    m.put(place, bytes, raw0);
    m.put(place + bytes, bytes, raw1);
    for (uint32_t n = 0; n < 8; ++n) m.ctx.gqr[n] = uint32_t(noise());  // the others lead elsewhere
    m.ctx.gqr[gqr] = load_gqr(type, scale) | (uint32_t(noise()) & 0xC0F8FFFFu);                              // so do the bits for stores, and the reserved ones
    m.ctx.r4.u64 = place;
    m.set_pair(2, 1, 2);
    m.set_pair(3, noise(), noise());
    m.set_pair(4, 3, 4);
    static uint32_t functions[8][2];
    uint32_t& function = functions[gqr][w];
    if (!function) function = m.at("load " + std::to_string(gqr) + " " + std::to_string(w));
    m.call(function);
    const uint64_t first = m.ctx.f3.u64, second = m.ctx.f3.ps1_u64;
    rest_mode();
    const uint64_t wanted = model_load(type, scale, raw0), other = w ? 0x3FF0000000000000ull : model_load(type, scale, raw1);
    if (first != wanted || second != other) {
        const std::string where = describe("load", type, scale, w, gqr);
        expect(first == wanted, "first half", where, first, wanted);
        expect(second == other, "second half", where, second, other);
    } else ++nue_test::checks();
    CHECK(m.ctx.f2.u64 == 1 && m.ctx.f2.ps1_u64 == 2 && m.ctx.f4.u64 == 3 && m.ctx.f4.ps1_u64 == 4 && m.ctx.r4.u64 == place);
}

void store_one(uint32_t type, uint32_t scale, int w, uint64_t first, uint64_t second) {
    static uint32_t turn;
    Machine& m = machine();
    const uint32_t gqr = turn % 8, place = kAt + turn / 8 % 8, bytes = value_bytes(type);
    ++turn;
    if (!is_single(first) && is_denormal(first)) first &= kSign;        // an ARM64 host reads a denormal double as 0 while NI is on; here it makes no difference
    m.set_pair(3, first, second);
    for (uint32_t n = 0; n < 8; ++n) m.ctx.gqr[n] = uint32_t(noise());
    m.ctx.gqr[gqr] = store_gqr(type, scale) | (uint32_t(noise()) & 0xFFFFC0F8u);
    m.ctx.r4.u64 = place;
    std::memset(m.memory.data() + kAt - 16, 0xEE, 48);
    static uint32_t functions[8][2];
    uint32_t& function = functions[gqr][w];
    if (!function) function = m.at("store " + std::to_string(gqr) + " " + std::to_string(w));
    ppc_write_fpscr(m.ctx, turn % 7 & 7, ~0u);
    m.call(function);
    rest_mode();
    const uint32_t wanted = model_store(type, scale, first), other = w ? (bytes == 1 ? 0xEEu : bytes == 2 ? 0xEEEEu : 0xEEEEEEEEu) : model_store(type, scale, second);
    const uint32_t found = m.get(place, bytes), found_other = m.get(place + bytes, bytes);
    if (found != wanted || found_other != other) {
        const std::string where = describe("store", type, scale, w, gqr);
        expect(found == wanted, "first value", where, found, wanted);
        expect(found_other == other, "second value", where, found_other, other);
    } else ++nue_test::checks();
    bool around = m.ctx.f3.u64 == first && m.ctx.f3.ps1_u64 == second;
    for (uint32_t a = kAt - 16; a < kAt + 32; ++a) if (a - place >= 2 * bytes) around &= m.memory[a] == 0xEE;
    CHECK(around);
}
}  // namespace

void every_load() {
    const uint32_t floats[] = {0, 0x80000000, 0x3F800000, 0xBF800000, 0x40490FDB, 0x7F800000, 0xFF800000, 0x7FD00000, 0xFFA00000, 0x7F800001, 0x00000001, 0x807FFFFF, 0x00800000, 0x7F7FFFFF};
    for (uint32_t type = 0; type < 8; ++type)
        for (uint32_t scale = 0; scale < 64; ++scale)
            for (int w = 0; w < 2; ++w) {
                if (value_bytes(type) == 1) for (uint32_t v = 0; v < 256; ++v) load_one(type, scale, w, v, (v * 7 + 129) & 0xFF);
                else if (value_bytes(type) == 2) {
                    for (const uint32_t v : {0u, 1u, 0x7FFFu, 0x8000u, 0x8001u, 0xFFFFu, 0x00FFu, 0xFF00u}) load_one(type, scale, w, v, v ^ 0x8001);
                    for (uint32_t v = scale; v < 0x10000; v += 509) load_one(type, scale, w, v, uint32_t(noise() & 0xFFFF));
                } else {
                    for (const uint32_t a : floats) for (const uint32_t b : floats) load_one(type, scale, w, a, b);
                    for (int k = 0; k < 50; ++k) load_one(type, scale, w, uint32_t(noise() >> 11), uint32_t(noise() >> 11));
                }
            }
}

void every_store() {
    // Around each limit and around each whole number; divided by the scale they are what has to be in the register.
    std::vector<double> values = {0, 0.25, 0.5, 0.999, 1, 1.5, 2.25, 3.75, 126.5, 127, 127.5, 128, 129, 254.75, 255, 255.5, 256, 300, 32766.5, 32767, 32767.5, 32768, 32769, 65534.5, 65535, 65535.5, 65536, 1e6, 1e25};
    for (size_t n = values.size(); n-- > 0;) values.push_back(-values[n]);
    const uint64_t special[] = {kInfinity, kInfinity | kSign, 0x7FFA000000000000, 0xFFF4000000000000, 0x7FF4000000000000, 0xFFFC000000000000,               // NaNs of both signs, quiet and signalling
        0x36A0000000000000, 0xB6A0000000000000, 0x380FFFFFC0000000, 0xB80FFFFFC0000000, 0x3810000000000000, 0x47EFFFFFE0000000, 0xC7EFFFFFE0000000, kSign};
    const uint64_t doubles[] = {0x3FF5555555555555, 0x406FFFFFFFFFFFFF, 0xC05FFFFFFFFFFFFF, 0x50123456789ABCDE, 0x7FEFFFFFFFFFFFFF, 0xFFEFFFFFFFFFFFFF, 0x7FF8000012345678, 1, 0x380FFFFFFFFFFFFF};
    for (uint32_t type = 0; type < 8; ++type)
        for (uint32_t scale = 0; scale < 64; ++scale)
            for (int w = 0; w < 2; ++w) {
                const auto number = [&](size_t n) { return double_bits(double(float(std::ldexp(values[n % values.size()], -signed_scale(scale))))); };
                for (size_t n = 0; n < values.size(); ++n) store_one(type, scale, w, number(n), number(n * 5 + 3));
                for (const uint64_t a : special) for (const uint64_t b : special) store_one(type, scale, w, a, b);
                for (const uint64_t a : special) { store_one(type, scale, w, a, number(noise() % 1000)); store_one(type, scale, w, number(noise() % 1000), a); }
                for (const uint64_t a : doubles) store_one(type, scale, w, a, number(noise() % 1000));       // a first half that is no single
                for (int k = 0; k < 20; ++k) store_one(type, scale, w, number(noise() % 1000), widened(uint32_t(noise() >> 13)));
            }
}

}  // namespace nue::legacy::ppc::test
