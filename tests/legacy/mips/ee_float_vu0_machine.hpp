// The machine of the tests of vector unit 0 (guest ee_float_vu0): the small one of pipeline_machine.hpp with somebody in it who answers for the unit, and what the checks need.
#pragma once

#include "ee_float_vu0.h"

#include "mips/pipeline_machine.hpp"
#include "nue_test.h"

#include <map>

namespace nue::legacy::mips::test {

struct UnitEnv { using Context = R5900Context; using Memory = UnitMemory; static constexpr Abi abi = Abi::eabi64; };
inline constexpr uint32_t kData = PipelineMachine<UnitEnv>::kData;               // free for a test
inline constexpr uint32_t kUnitData = 0x11004000;                                // where the Emotion Engine sees the unit's data memory

inline bool same(const Vec4& a, const Vec4& b) { return std::memcmp(&a, &b, 16) == 0; }
inline std::string text(const Vec4& v) {
    char s[40];
    std::snprintf(s, sizeof s, "%08x %08x %08x %08x", unsigned(v.u32[0]), unsigned(v.u32[1]), unsigned(v.u32[2]), unsigned(v.u32[3]));
    return s;
}
constexpr Vec4 vec(uint32_t x, uint32_t y, uint32_t z, uint32_t w) { return Vec4{.u32 = {x, y, z, w}}; }
inline void expect(const Vec4& got, const Vec4& wanted, const std::string& what) {
    if (!same(got, wanted)) std::printf("  %s: %s instead of %s\n", what.c_str(), text(got).c_str(), text(wanted).c_str());
    CHECK(same(got, wanted));
}
inline void expect(uint32_t got, uint32_t wanted, const std::string& what) {
    if (got != wanted) std::printf("  %s: %08x instead of %08x\n", what.c_str(), unsigned(got), unsigned(wanted));
    CHECK(got == wanted);
}
inline const Vec4 kConstant = vec(0, 0, 0, 0x3F800000);
inline const Vec4 kGarbage = vec(0x1337, 0x1338, 0x1339, 0x133A);

// The test's machine, with somebody to answer for the vector unit: it writes down what it is asked.
class UnitMachine final : public Host<R5900Context> {
public:
    UnitMachine() : inner(NUE_GUEST_DIR_ee_float_vu0 "/ee_float_vu0.nmp", eev_module), ctx(inner.ctx) {
        ctx.host = this;
        ctx.vf[0] = kConstant;
        for (const ProgramSymbol& s : inner.program.symbols) functions_[s.name] = inner[s.name.c_str()];
    }
    PipelineMachine<UnitEnv> inner;
    R5900Context& ctx;

    void run(const std::string& name) {
        const auto f = functions_.find(name);
        if (f == functions_.end()) { std::printf("the guest has no function %s\n", name.c_str()); std::exit(1); }
        call_guest<UnitEnv>(ctx, inner.base(), f->second);
        CHECK(same(ctx.vf[0], kConstant));
        CHECK_EQ(ctx.vi[0], 0);
    }
    uint32_t call(const std::string& name, uint32_t x = 0, uint32_t y = 0) {
        set32(ctx.r[4], x);
        set32(ctx.r[5], y);
        run(name);
        return lo32(ctx.r[2]);
    }
    Vec4 quad(uint32_t address) { Vec4 v; std::memcpy(&v, inner.base() + UnitMemory::fold(address), 16); return v; }
    void set_quad(uint32_t address, const Vec4& v) { std::memcpy(inner.base() + UnitMemory::fold(address), &v, 16); }

    struct Asked { Cop2 what; uint32_t reg; uint64_t value; };
    std::vector<Asked> asked;
    uint64_t answer = 0;
    unsigned device_loads = 0;

    void run(R5900Context& c, uint8_t* base, uint32_t until) override { inner.table.run(c, base, until); }
    void checkpoint(R5900Context& c, uint8_t* base) override { inner.checkpoint(c, base); }
    void missing(R5900Context& c, uint8_t* base) override { inner.missing(c, base); }
    uint64_t cop2(R5900Context&, uint8_t*, uint32_t, Cop2 what, uint32_t reg, uint64_t value) override {
        asked.push_back({what, reg, value});
        return what == Cop2::read_unit1 ? 0xF0000000u + reg : answer;
    }
    Reg128 device_read128(R5900Context&, uint32_t) override { ++device_loads; return {}; }

private:
    std::map<std::string, uint32_t> functions_;
};
using Cop2 = Host<R5900Context>::Cop2;

}  // namespace nue::legacy::mips::test
