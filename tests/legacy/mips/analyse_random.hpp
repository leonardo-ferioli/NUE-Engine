// Programs made at random, some forty functions each, with what is hard to tell apart when the names are gone: loops whose condition is at the end, switches with their tables after the function or at the end
// of the program, early returns, tail calls, returns through another register, functions that run on into the next one, calls that do not come back at the end of a function, data and padding between
// functions. Each function is called, or handed over by its address, or only in a table of data, or mentioned by nobody. Without names the analysis has to give exactly the functions and tables that were
// written.
#pragma once

#include "analyse_report.hpp"

namespace nue::legacy::mips::test {

class RandomProgram {
public:
    struct Switch { uint32_t jump = 0; std::vector<uint32_t> targets; };
    Program program;
    std::vector<Switch> switches;

    RandomProgram(Profile profile, uint32_t seed) : a_(0x80010000, big_endian(profile)), state_(seed * 2654435761u + 1) {
        constexpr int kFunctions = 40;
        std::vector<Plan> plans(kFunctions);
        for (int n = 0; n <= kFunctions; ++n) labels_.push_back(a_.label());             // the last one never comes back
        fatal_ = labels_.back();
        std::vector<int> in_data;
        for (int n = 0; n < kFunctions; ++n) {
            Plan& p = plans[size_t(n)];
            const bool entered = n && plans[size_t(n) - 1].runs_on;       // from the function before it, and by a call
            const unsigned found = n && !entered ? below(4) : 0;           // called, taken, in data, not at all
            p.data_before = n && !entered && below(6) == 0;
            p.framed = n == 0 || below(10) < 6 || (p.data_before && found != 0);          // after data only a frame tells that a function begins
            if (n && found < 2) {
                int by = int(below(unsigned(n)));
                while (!plans[size_t(by)].framed) --by;                    // main has a frame
                (found == 0 ? plans[size_t(by)].calls : plans[size_t(by)].takes).push_back(n);
            }
            if (found == 2) in_data.push_back(n);
            p.runs_on = !p.framed && found == 0 && n + 1 < kFunctions && below(5) == 0;
            p.by_another_way = !p.framed && !p.runs_on && below(6) == 0;
            p.never_returns = n == 0 || (p.framed && below(6) == 0);
        }
        for (int n = 0; n < kFunctions; ++n) {
            Plan& p = plans[size_t(n)];
            // What follows a call that does not come back is recognised because it returns, or makes a frame.
            const bool after_never = n && plans[size_t(n) - 1].never_returns;
            if (after_never && !p.framed) p.runs_on = p.by_another_way = false;
            if (p.runs_on || p.by_another_way || p.never_returns || (after_never && !p.framed) || below(5)) continue;
            const int to = int(below(kFunctions));
            if (to != n && (p.framed || to < n || plans[size_t(to)].framed)) p.tail = to;
        }
        for (int n = 0; n < kFunctions; ++n) function(n, plans[size_t(n)]);
        a_.function("fatal");
        a_.bind(fatal_);
        a_.b(fatal_);
        a_.nop();
        a_.end_function();
        write_tables();
        for (int n : in_data) {
            a_.pointer(labels_[size_t(n)]);
            if (below(3) == 0) a_.word(below(100));
        }
        a_.word(kNoInstruction);
        program = a_.program(profile, "random");
        for (const Pending& t : written_) {
            Switch s;
            s.jump = t.jump;
            for (const auto& e : t.entries) {
                const uint32_t target = a_.address_of(e);
                if (std::find(s.targets.begin(), s.targets.end(), target) == s.targets.end()) s.targets.push_back(target);
            }
            switches.push_back(std::move(s));
        }
    }

private:
    static constexpr uint32_t kNoInstruction = 1;                          // no processor of the family has it, in either byte order
    struct Plan { bool framed = false, data_before = false, runs_on = false, by_another_way = false, never_returns = false; std::vector<int> calls, takes; int tail = -1; };
    struct Pending { uint32_t jump; Assembler::Label table; std::vector<Assembler::Label> entries; };

    uint32_t below(uint32_t n) {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_ % n;
    }
    void compute() {
        switch (below(5)) {
        case 0: a_.addu(v0, v0, a1); break;
        case 1: a_.xori(v0, v0, below(1000)); break;
        case 2: a_.sll(a2, v0, below(5)); break;
        case 3: a_.addiu(a3, a1, int32_t(below(100))); break;
        default: a_.slt(a2, v0, v1); break;
        }
    }
    void slot() { if (below(2)) a_.nop(); else compute(); }
    void go(Assembler::Label to) { if (below(2)) a_.j(to); else a_.b(to); }

    void leave_function(const Plan& p, int tail) {
        if (p.framed) { a_.lw(ra, 28, sp); a_.nop(); }
        if (tail >= 0) a_.j(labels_[size_t(tail)]); else a_.jr(p.by_another_way ? t3 : ra);
        if (p.framed) a_.addiu(sp, sp, 32); else slot();
    }

    void choose(const Plan& p, int depth) {                                // a switch
        const uint32_t count = 2 + below(5);
        Pending t{0, a_.label(), {}};
        std::vector<Assembler::Label> cases;
        for (uint32_t n = 0; n < count; ++n) cases.push_back(a_.label());
        t.entries = cases;
        for (uint32_t n = below(4); n; --n) t.entries.push_back(cases[below(count)]);
        std::swap(t.entries[0], t.entries[below(uint32_t(t.entries.size()))]);
        const auto otherwise = a_.label(), end = a_.label();
        const bool base_first = below(2) != 0;
        a_.sltiu(at, a0, int32_t(t.entries.size()));
        if (base_first) a_.la(t2, t.table);
        a_.beq(at, zero, otherwise);
        a_.sll(t1, a0, 2);
        if (base_first) { a_.addu(t1, t1, t2); a_.lw(t1, 0, t1); } else { a_.lui_high(at, t.table); a_.addu(at, at, t1); a_.lw_low(t1, t.table, at); }
        a_.nop();
        t.jump = a_.here();
        a_.jr(t1);
        a_.nop();
        for (uint32_t n = 0; n < count; ++n) {
            a_.bind(cases[n]);
            compute();
            if (below(3) == 0) statement(p, depth + 1);
            switch (below(4)) {
            case 0: break;                                                 // into the next case
            case 1: leave_function(p, -1); break;
            default: go(end); slot(); break;
            }
        }
        a_.bind(otherwise);
        compute();
        a_.bind(end);
        compute();
        pending_.push_back(std::move(t));
    }

    void statement(const Plan& p, int depth) {
        const unsigned kind = depth > 2 ? 0 : below(7);
        switch (kind) {
        case 1: {
            const auto loop = a_.bound();
            statement(p, depth + 1);
            a_.addiu(v1, v1, -1);
            a_.bne(v1, zero, loop);
            slot();
            break;
        }
        case 2: {                                                          // the condition at the end, and a jump to it first
            const auto body = a_.label(), condition = a_.label();
            go(condition);
            slot();
            a_.bind(body);
            statement(p, depth + 1);
            compute();
            a_.bind(condition);
            a_.addiu(v1, v1, -1);
            a_.bgtz(v1, body);
            slot();
            break;
        }
        case 3: {
            const auto other = a_.label(), end = a_.label();
            a_.beq(v0, a1, other);
            slot();
            statement(p, depth + 1);
            go(end);
            slot();
            a_.bind(other);
            statement(p, depth + 1);
            a_.bind(end);
            compute();
            break;
        }
        case 4: choose(p, depth); break;
        case 5: {
            const auto on = a_.label();
            a_.bne(v0, zero, on);
            slot();
            leave_function(p, -1);
            a_.bind(on);
            break;
        }
        case 6: {
            const auto end = a_.label();
            a_.blez(v0, end);
            slot();
            statement(p, depth + 1);
            a_.bind(end);
            break;
        }
        default: for (uint32_t n = 1 + below(4); n; --n) compute(); break;
        }
    }

    void function(int number, const Plan& p) {
        if (p.data_before) {
            a_.word(kNoInstruction);
            a_.text("some text");
            a_.align(4);
            a_.word(0x3F800000 + below(1000));
            a_.word(kNoInstruction);
        }
        a_.function("f" + std::to_string(number));
        a_.bind(labels_[size_t(number)]);
        if (p.framed) { a_.addiu(sp, sp, -32); a_.sw(ra, 28, sp); }
        if (p.by_another_way) a_.move(t3, ra);
        a_.addu(v0, a0, a1);
        a_.addiu(v1, zero, int32_t(1 + below(20)));
        for (uint32_t n = 1 + below(3); n; --n) statement(p, 0);
        for (int callee : p.calls) {
            a_.jal(labels_[size_t(callee)]);
            slot();
            if (below(2)) statement(p, 1);
        }
        for (int taken : p.takes) { a_.la(a0, labels_[size_t(taken)]); a_.sw(a0, 16, sp); }
        if (p.never_returns) { a_.jal(fatal_); slot(); } else if (!p.runs_on) leave_function(p, p.tail);
        a_.end_function();
        if (p.runs_on) return;                                             // nothing may come between the two
        if (below(3) == 0) write_tables();
        if (below(3) == 0) a_.align(16);
    }

    void write_tables() {
        for (Pending& t : pending_) {
            a_.bind(t.table);
            for (const auto& e : t.entries) a_.pointer(e);
            written_.push_back(std::move(t));
        }
        pending_.clear();
    }

    Assembler a_;
    uint32_t state_;
    std::vector<Assembler::Label> labels_;
    Assembler::Label fatal_;
    std::vector<Pending> pending_, written_;
};

inline bool has_switches(const Result& r, const std::vector<RandomProgram::Switch>& switches) {
    size_t found = 0;
    for (const GuestFunction& g : r.analysis.functions) for (const JumpTable& t : g.tables)
        for (const RandomProgram::Switch& s : switches) found += t.jump == s.jump && t.targets == s.targets;
    if (found == switches.size()) return true;
    std::printf("  %zu switches, found %zu\n", switches.size(), found);
    return false;
}

TEST_CASE(random_programs) {
    size_t tables = 0;
    for (const Profile profile : kProfiles) for (uint32_t seed = 1; seed <= 120; ++seed) {
        const RandomProgram random(profile, seed);
        const int before = nue_test::failures();
        const Result named = run_analysis(random.program), bare = run_analysis(stripped(random.program));
        CHECK(as_assembled(named, random.program));
        CHECK(as_assembled(bare, random.program));
        CHECK(has_switches(named, random.switches));
        CHECK(has_switches(bare, random.switches));
        CHECK(same(named.analysis, bare.analysis));
        for (const GuestFunction& g : bare.analysis.functions) CHECK(g.unreached.empty() && !g.leaves_by_pointer);
        if (seed == 1) {
            Config config;
            CHECK(read_back(random.program, bare.analysis, &config));
            CHECK(same(bare.analysis, run_analysis(stripped(random.program), config).analysis));
        }
        tables += random.switches.size();
        if (nue_test::failures() != before) std::printf("  ... seed %u for %s\n", unsigned(seed), profile_name(profile));
    }
    CHECK(tables > 5000);                                                  // the generator does what it is for
}

}  // namespace nue::legacy::mips::test
