// No instruction is forgotten: every one of the base set and of the 64-bit additions is written by one of the groups integer, compare, rotate, load and store or
// system, or it is in the list below of those that others write or that stop. Also what no guest of these tests can show yet: a 16-bit immediate that a relocation
// fills is asked of the emitter in every instruction that has one, and every store that goes to the write-gather pipe is written as one.
#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace nue::legacy::ppc;
using namespace nue::legacy::ppc::tool;

namespace {
constexpr uint32_t kAt = 0x1000;
constexpr bool (*kGroups[])(Emitter&) = {&emit_integer, &emit_compare, &emit_rotate, &emit_load_store, &emit_system};

// Written by recomp/branch.cpp and recomp/float.cpp.
const std::vector<Op> kOthers = {Op::b, Op::bc, Op::bcctr, Op::bclr, Op::fabs, Op::fadd, Op::fadds, Op::fcmpo, Op::fcmpu, Op::fctiw, Op::fctiwz, Op::fdiv, Op::fdivs, Op::fmadd, Op::fmadds,
    Op::fmr, Op::fmsub, Op::fmsubs, Op::fmul, Op::fmuls, Op::fnabs, Op::fneg, Op::fnmadd, Op::fnmadds, Op::fnmsub, Op::fnmsubs, Op::fres, Op::frsp, Op::frsqrte, Op::fsel, Op::fsub, Op::fsubs,
    Op::mcrfs, Op::mffs, Op::mtfsb0, Op::mtfsb1, Op::mtfsf, Op::mtfsfi, Op::fcfid, Op::fctid, Op::fctidz, Op::fsqrt, Op::fsqrts};
// README.md of this folder says why.
const std::vector<Op> kStop = {Op::mfsr, Op::mfsrin, Op::mtsr, Op::mtsrin, Op::mtsrd, Op::mtsrdin, Op::slbia, Op::slbie, Op::tlbie, Op::tlbsync, Op::eciwx, Op::ecowx, Op::rfid};
// No statement at all: caches and hints.
const std::vector<Op> kNothing = {Op::dcbf, Op::dcbi, Op::dcbst, Op::dcbt, Op::dcbtst, Op::icbi};

bool in(const std::vector<Op>& list, Op op) { return std::find(list.begin(), list.end(), op) != list.end(); }
bool has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

// The fields filled so that no register is 0 and no two are the same.
uint32_t word_of(Op op) {
    uint32_t word = info(op).pattern;
    int32_t next = 3;
    for (const Field f : info(op).operands) {
        if (f == Field::none) break;
        const FieldInfo& d = info(f);
        int32_t value = 1;
        if (d.kind == Kind::Gpr || d.kind == Kind::Fpr || d.kind == Kind::CrField || d.kind == Kind::CrBit) value = next++;
        else if (d.kind == Kind::Offset) value = 8;
        else if (d.kind == Kind::Spr || f == Field::tbr) value = 268;
        else if (f == Field::crm) value = 0x80;
        uint32_t v = uint32_t(value >> d.shift);
        size_t parts = 0;
        while (parts < 3 && d.part[parts].last != d.part[parts].first) ++parts;
        while (parts-- > 0) {
            const uint32_t size = uint32_t(d.part[parts].last - d.part[parts].first);
            word |= (v & ((1u << size) - 1)) << (32 - d.part[parts].last);
            v >>= size;
        }
    }
    return word;
}

struct Written { int groups = 0; std::string text; };
Written write(Unit& u, uint32_t word) {
    Function f;
    f.address = kAt;
    f.size = 8;
    Emitter e(u, f);
    e.i = decode(word, kAt, *u.cpu);
    Written w;
    for (const auto group : kGroups) if (group(e)) ++w.groups;
    w.text = e.text;
    return w;
}
bool balanced(const std::string& s) {
    int curly = 0, round = 0;
    for (const char c : s) {
        curly += c == '{' ? 1 : c == '}' ? -1 : 0;
        round += c == '(' ? 1 : c == ')' ? -1 : 0;
        if (curly < 0 || round < 0) return false;
    }
    return curly == 0 && round == 0;
}

TEST_CASE(every_instruction) {
    for (const Cpu cpu : {Cpu::Cell, Cpu::Gekko, Cpu::Broadway, Cpu::Espresso})
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const Op op = Op(n);
            if ((info(op).ext != Ext::Base && info(op).ext != Ext::Ppc64) || !profile(cpu).has(info(op).ext)) continue;
            Unit u;
            u.cpu = &profile(cpu);
            u.program.name = "guest";
            const uint32_t word = word_of(op);
            if (decode(word, kAt, *u.cpu).op != op) { CHECK(decode(word, kAt, *u.cpu).op != Op::invalid); continue; }        // the operands made another one of it (mtocrf)
            const Written w = write(u, word);
            const bool ours = !in(kOthers, op);
            const bool stops = has(w.text, "PPC_STOP(Unimplemented, 0x1000, \"") && has(w.text, info(op).name);
            const bool good = w.groups == (ours ? 1 : 0) && stops == in(kStop, op) && w.text.empty() == (!ours || in(kNothing, op)) && balanced(w.text) && u.problems.empty();
            CHECK(good);
            if (!good) std::printf("  %s on %s: %d groups, text: %s\n", info(op).name, profile(cpu).name, w.groups, w.text.c_str());
        }
}

TEST_CASE(relocated_immediates) {
    Target target;
    target.at = kAt;
    target.target = 0x10;
    target.target_section = 2;
    target.type = 4;                                                    // R_PPC_ADDR16_LO
    int seen = 0;
    for (const Cpu cpu : {Cpu::Cell, Cpu::Gekko})
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const OpInfo& o = info(Op(n));
            const bool immediate = std::any_of(std::begin(o.operands), std::end(o.operands), [](Field f) { return f == Field::simm || f == Field::uimm || f == Field::offset; });
            if (!immediate || (o.ext != Ext::Base && o.ext != Ext::Ppc64) || !profile(cpu).has(o.ext)) continue;
            Unit u;
            u.cpu = &profile(cpu);
            u.program.name = "guest";
            u.immediates[kAt] = &target;
            const Written w = write(u, word_of(Op(n)));
            const bool good = has(w.text, "int16_t((guest_bases[2] + 0x10u))");
            CHECK(good);
            if (!good) std::printf("  %s: %s\n", o.name, w.text.c_str());
            ++seen;
        }
    CHECK(seen > 50);
}

TEST_CASE(pipe_stores) {
    int seen = 0;
    for (size_t n = 1; n < size_t(Op::count); ++n) {
        const Op op = Op(n);
        if (info(op).ext != Ext::Base || op == Op::stwcx_rc) continue;                           // a conditional store to the pipe does not exist
        Unit u;
        u.cpu = &profile(Cpu::Gekko);
        const uint32_t word = word_of(op);
        const Written before = write(u, word);
        if (!has(before.text, "PPC_STORE_U")) continue;
        u.pipe_stores.insert(kAt);
        const Written w = write(u, word);
        const bool good = has(w.text, "PPC_PIPE_U") && !has(w.text, "PPC_STORE_U") && balanced(w.text);
        CHECK(good);
        if (!good) std::printf("  %s: %s\n", info(op).name, w.text.c_str());
        ++seen;
    }
    CHECK_EQ(seen, 26);                                                 // stb sth stw stfs stfd, four forms each; sthbrx stwbrx stfiwx stmw stswi stswx
}
}  // namespace

TEST_MAIN_BEGIN
RUN(every_instruction);
RUN(relocated_immediates);
RUN(pipe_stores);
TEST_MAIN_END
