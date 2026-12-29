// Fetch shaders: what GX2InitFetchShaderEx writes is read back as the layout that it was made from, for every format; then layouts that other compilers write, and those that are none.
#include "latte_asm.hpp"
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "nue_test.h"

#include <cstdio>
#include <string>

namespace latte = nue::legacy::wiiu::latte;
using latte::AttribStream;
using latte::Fetch;

static constexpr uint32_t kXyzw = 0x00010203;

static std::vector<uint8_t> bytes_of(const std::vector<uint32_t>& words) {
    std::vector<uint8_t> b;
    for (const uint32_t w : words) for (uint32_t n = 0; n < 4; ++n) b.push_back(uint8_t(w >> n * 8));
    return b;
}

TEST_CASE(every_format) {
    // GX2AttribFormat's twenty types: the data format of the processor, and the byte order for "default".
    static constexpr struct { uint8_t type, data, endian; } kFormats[] = {
        {0x00, 1, 0},  {0x01, 2, 0},  {0x02, 5, 1},  {0x03, 6, 1},  {0x04, 7, 0},  {0x05, 13, 2}, {0x06, 14, 2}, {0x07, 15, 1}, {0x08, 16, 1}, {0x09, 22, 2},
        {0x0A, 26, 0}, {0x0B, 27, 2}, {0x0C, 29, 2}, {0x0D, 30, 2}, {0x0E, 31, 1}, {0x0F, 32, 1}, {0x10, 47, 2}, {0x11, 48, 2}, {0x12, 34, 2}, {0x13, 35, 2},
    };
    for (const auto& f : kFormats) {
        for (const uint32_t flags : {0u, 0x100u, 0x200u, 0x300u, 0x800u, 0xA00u}) {
            const AttribStream a{7, 3, 20, f.type | flags, 0, 0, 0x02010005, 3};
            const std::vector<uint8_t> code = latte::make_fetch_shader({&a, 1});
            std::vector<Fetch> out;
            std::string error;
            CHECK(latte::read_fetch_shader(code, out, &error));
            CHECK_STR(error.c_str(), "");
            CHECK_EQ(out.size(), size_t(1));
            if (out.size() != 1) continue;
            Fetch expected;
            expected.semantic = 7; expected.buffer = 3; expected.offset = 20; expected.format = f.data; expected.endian = f.endian;
            expected.number = flags & 0x800 ? 2 : flags & 0x100 ? 1 : 0;
            expected.is_signed = (flags & 0x200) != 0;
            expected.select = {2, 1, 0, 5};
            CHECK(out[0] == expected);
        }
    }
}

TEST_CASE(many_attributes) {
    // More than sixteen take a second clause; the size that GX2 asks for is enough for all of them.
    std::vector<AttribStream> streams;
    for (uint32_t n = 0; n < 37; ++n) streams.push_back({n, n % 16, n * 4, 0x0A, 0, 0, kXyzw, 0});
    const std::vector<uint8_t> code = latte::make_fetch_shader(streams);
    CHECK_EQ(code.size() % 8, size_t(0));
    CHECK(code.size() <= latte::fetch_shader_bytes(37));
    std::vector<Fetch> out;
    CHECK(latte::read_fetch_shader(code, out, nullptr));
    CHECK_EQ(out.size(), size_t(37));
    for (uint32_t n = 0; n < out.size(); ++n) { CHECK_EQ(int(out[n].semantic), int(n)); CHECK_EQ(int(out[n].buffer), int(n % 16)); CHECK_EQ(out[n].offset, n * 4); }
    for (uint32_t n = 0; n < 40; ++n) CHECK(latte::make_fetch_shader({streams.data(), std::min<size_t>(n, 37)}).size() <= latte::fetch_shader_bytes(n));
}

TEST_CASE(instances) {
    // Every instance, every second one, every third one: two step rates are all that there are.
    const std::vector<AttribStream> streams = {
        {0, 0, 0, 0x11, 0, 0, kXyzw, 3}, {1, 1, 0, 0x11, 1, 1, kXyzw, 3}, {2, 2, 0, 0x11, 1, 2, kXyzw, 3}, {3, 3, 0, 0x11, 1, 3, kXyzw, 3}, {4, 4, 0, 0x11, 1, 2, kXyzw, 3},
    };
    const auto rates = latte::fetch_shader_divisors(streams);
    CHECK_EQ(rates[0], 2u);
    CHECK_EQ(rates[1], 3u);
    std::vector<Fetch> out;
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader(streams), out, nullptr));
    CHECK_EQ(out.size(), size_t(5));
    if (out.size() != 5) return;
    static constexpr int kSteps[5] = {0, 3, 1, 2, 1};
    for (uint32_t n = 0; n < 5; ++n) { CHECK_EQ(int(out[n].step), kSteps[n]); CHECK_EQ(out[n].per_instance, n != 0); }
}

TEST_CASE(nothing_to_fetch) {
    std::vector<Fetch> out(3);
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader({}), out, nullptr));
    CHECK(out.empty());
}

TEST_CASE(written_by_hand) {
    // VTX_FETCH names a register instead of a semantic.
    latte_asm::Program p;
    latte_asm::Vtx v;
    v.op = 0; v.buffer = 160; v.target = 5; v.format = 31; v.number = 2; v.no_zero = true; v.is_signed = true; v.endian = 1; v.offset = 8; v.bytes = 8;
    p.vtx({v}).flow(latte_asm::RETURN);
    std::vector<Fetch> out;
    std::string error;
    CHECK(latte::read_fetch_shader(bytes_of(p.words(false)), out, &error));
    CHECK_STR(error.c_str(), "");
    CHECK_EQ(out.size(), size_t(1));
    if (out.empty()) return;
    CHECK(out[0].to_register && out[0].no_zero && out[0].is_signed);
    CHECK_EQ(int(out[0].semantic), 5);
    CHECK_EQ(int(out[0].number), 2);
}

TEST_CASE(not_a_layout) {
    const auto fails = [](const latte_asm::Program& p, const char* reason) {
        std::vector<Fetch> out;
        std::string error;
        CHECK(!latte::read_fetch_shader(bytes_of(p.words(false)), out, &error));
        const bool said = error.find(reason) != std::string::npos;
        CHECK(said);
        if (!said) std::printf("  \"%s\" is not in \"%s\"\n", reason, error.c_str());
    };
    using namespace latte_asm;
    fails(Program().alu({{mov(x(1), one())}}).flow(RETURN), "tessellation");
    fails(Program().tex({Tex{}}).flow(RETURN), "texture");
    Vtx v;
    v.op = 1; v.buffer = 128;
    fails(Program().vtx({v}).flow(RETURN), "buffer 128");
    v.buffer = 160; v.format = 9;
    fails(Program().vtx({v}).flow(RETURN), "data format 9");
    fails(Program().flow(EMIT_VERTEX).flow(RETURN), "EMIT_VERTEX");
}

TEST_MAIN_BEGIN
    RUN(every_format);
    RUN(many_attributes);
    RUN(instances);
    RUN(nothing_to_fetch);
    RUN(written_by_hand);
    RUN(not_a_layout);
TEST_MAIN_END
