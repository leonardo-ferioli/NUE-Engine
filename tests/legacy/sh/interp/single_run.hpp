// Generated code against the interpreter, one instruction at a time (test_single_sh2.cpp, test_single_sh4.cpp). The guests are those that the tests of legacy_sh translate, every instruction with every choice of registers that
// matters, alone and in the slot of `rts` (pipeline_cases.hpp, fpu_cases.hpp), and one of this module with every jump and every kind of slot (single_jumps.hpp). Sixteen states made by chance for each: registers, memory, time,
// what the host was asked for. No row of the table may be left out.
#pragma once

#include "fpu_cases.hpp"
#include "fpu_memory.hpp"
#include "pipeline_memory.hpp"
#include "single_jumps.hpp"
#include "single_mistakes.hpp"

#include <memory>
#include <set>

namespace nue::legacy::sh::test {

inline constexpr unsigned kRuns = 16;

// Where the memory is that registers point to: a window of 4 KiB, used from its middle.
struct Window { uint32_t address; uint32_t middle(Chance& chance) const { return address + 0x800 + (chance.bits() & 0x3F8); } };

struct Tried {                                                   // over everything that a test program runs
    std::set<Op> rows;
    unsigned results = 0, complaints = 0;
};
inline Tried& tried() { static Tried t; return t; }

inline std::string slot_name(const SlotWord& s) { return std::string(isa::row(s.op).name) + "(" + std::to_string(s.n) + "," + std::to_string(s.m) + "," + std::to_string(s.raw) + ")"; }

inline void report(const std::string& name, uint32_t address, unsigned run, const Context& s, const std::string& difference) {
    ++nue_test::failures();
    if (++tried().complaints > 12) return;
    std::printf("  FAIL %s at %08X, run %u: %s\n    from", name.c_str(), unsigned(address), run, difference.c_str());
    for (unsigned k = 0; k < 16; ++k) std::printf(" %X", unsigned(s.r[k]));
    std::printf(", pr %X, sr %X, T %u, gbr %X, fpscr %X\n", unsigned(s.pr), unsigned(s.sr), unsigned(s.t), unsigned(s.gbr), unsigned(s.fpscr));
}

// One guest whose functions are single instructions.
template <class M, Profile P> class SingleTest {
public:
    using Machine = Both<M, P>;

    SingleTest(const char* file, const CodeModule& module, size_t ram, uint32_t window) : both_(std::make_unique<Machine>(file, module, ram)), window_{window}, chance_(0x2545F491u) {
        both_->fill(window, 0x1000, chance_);
        tried().complaints = 0;
    }

    Machine& machine() { return *both_; }

    // ---- the instructions of pipeline_cases.hpp and fpu_cases.hpp. `mistake`: only its instruction, and only counted. Returns how many runs were not the same
    unsigned instructions(const std::vector<Case>& cases, const MistakeCase* mistake = nullptr) {
        unsigned wrong = 0;
        for (const Case& c : cases) wrong += instruction(c.op, c.address, kCaseBytes, mistake, [&] { return std::string(isa::row(c.op).name) + " n=" + std::to_string(c.n) + " m=" + std::to_string(c.m) + " raw=" + std::to_string(c.raw) + (c.slot ? " in a slot" : ""); });
        return wrong;
    }
    unsigned instructions(const std::vector<FpuCase>& cases, const MistakeCase* mistake = nullptr) {
        unsigned wrong = 0;
        for (const FpuCase& c : cases)
            wrong += instruction(c.op, c.address, kFpuCaseBytes, mistake, [&] {
                return std::string(isa::row(c.op).name) + " n=" + std::to_string(c.n) + " m=" + std::to_string(c.m) + (c.form == FpuCase::slot ? " in a slot" : c.form == FpuCase::known ? " in the mode " + std::to_string(c.mode >> 19) : "");
            });
        return wrong;
    }

    // ---- the jumps
    unsigned jumps(const std::vector<JumpCase>& cases, const MistakeCase* mistake = nullptr) {
        unsigned wrong = 0;
        for (const JumpCase& c : cases) {
            if (mistake && mistake->op != c.op) continue;
            if (!mistake) { tried().rows.insert(c.op); tried().rows.insert(c.slot.op); }
            for (unsigned run = 0; run < kRuns; ++run) {
                Context s = any_processor<P>(chance_);
                // In both banks: `rte` and `ldc ...,sr` may bring the other one for the slot. No number made by chance may point to a store queue: generated code only looks there where the tool saw it (README.md).
                for (unsigned r : {4u, 6u}) for (uint32_t* to : {&s.r[r], &s.bank[r]}) *to = run & 1 ? window_.middle(chance_) : outside<P>(chance_) & ~3u;
                s.r[15] = window_.middle(chance_);               // where `rte` of the SH-2 finds what it takes back
                if (P == Profile::sh4 && run & 2) s.r[7] = 0xE0000000u | (chance_.bits() & 0x03FFFFE0u);
                if (c.asks) s.r[1] = register_of(c);
                s.pr = outside<P>(chance_);
                wrong += once(c.address, kJumpBytes, s, mistake, Time::owed, run, run & 1 ? outside<P>(chance_) : 0,
                              [&] { return std::string(isa::row(c.op).name) + (c.asks ? " to where only the test knows" : "") + ", slot " + slot_name(c.slot); });
            }
        }
        return wrong;
    }

private:
    template <class Name> unsigned instruction(Op op, uint32_t address, uint32_t bytes, const MistakeCase* mistake, Name&& name) {
        if (mistake && mistake->op != op) return 0;
        if (!mistake) tried().rows.insert(op);
        const uint32_t flags = isa::row(op).flags;
        const bool addresses = (flags & (isa::kLoad | isa::kStore)) != 0 && !(flags & isa::kPcRelative);
        unsigned wrong = 0;
        for (unsigned run = 0; run < kRuns; ++run) {
            Context s = any_processor<P>(chance_);
            if (addresses) {                                     // whichever register the instruction takes for one: all of them point to memory, or all to devices
                for (uint32_t& r : s.r) r = run & 1 ? window_.middle(chance_) : outside<P>(chance_);
                if ((run & 3) == 3) s.r[0] = chance_.bits() & 0x78;                       // so that @(R0,Rn) is memory too
                s.gbr = run & 1 ? window_.middle(chance_) : outside<P>(chance_);
            }
            s.pr = outside<P>(chance_);
            if ((op == Op::mac_w || op == Op::mac_l) && run & 4) {                       // sums that do not fit: the accumulator begins near one of its ends
                const uint32_t missing = chance_.below(0x1000), sign = run & 8 ? 0xFFFFFFFFu : 0;
                s.s = 1;
                s.macl = (op == Op::mac_w ? 0x7FFFFFFFu - missing : 0xFFFFFFFFu - missing) ^ sign;
                if (op == Op::mac_l) s.mach = 0x7FFFu ^ sign;
            }
            wrong += once(address, bytes, s, mistake, Time::checkpoints, run, 0, name);
        }
        return wrong;
    }
    template <class Name> unsigned once(uint32_t address, uint32_t bytes, const Context& state, const MistakeCase* mistake, Time time, unsigned run, uint32_t trap_to, Name&& name) {
        both_->mistake = nullptr;
        if (mistake)
            both_->mistake = [mistake](const isa::Instruction& i, Context& ctx, uint8_t* base) {
                if (i.op != mistake->op) return false;
                mistake->run(i, ctx, base);
                return true;
            };
        both_->run_inside(address, bytes, state, trap_to);
        const std::string difference = both_->difference(time);
        if (mistake) return !difference.empty();
        ++nue_test::checks();
        ++tried().results;
        if (difference.empty()) return 0;
        report(name(), address, run, state, difference);
        return 1;
    }

    std::unique_ptr<Machine> both_;
    Window window_;
    Chance chance_;
};

// Every row that the processor has was run.
inline void check_rows(Profile p) {
    unsigned rows = 0;
    for (unsigned o = 1; o < unsigned(Op::count); ++o) {
        const isa::Row& row = isa::row(Op(o));
        if (row.level > (p == Profile::sh4 ? 4 : 2)) continue;
        ++rows;
        if (tried().rows.count(Op(o))) continue;
        std::printf("  no case for %s\n", row.name);
        CHECK(tried().rows.count(Op(o)) != 0);
    }
    CHECK_EQ(rows, p == Profile::sh4 ? 209u : 142u);
    std::printf("  %u instructions, %u results\n", rows, tried().results);
}

inline void check_noticed(const MistakeCase& m, unsigned differences) {
    std::printf("  %s: %s: %u results are not the same\n", m.group, m.what, differences);
    CHECK(differences > 0);
}

}  // namespace nue::legacy::sh::test
