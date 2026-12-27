// A function for each instruction that the recompiler translates, in three ways: 0 with scratch registers for operands, 1 with one register for all of them, 2 with registers that
// belong to the caller, which it saves and restores. It takes them, XER, CR and CTR from the block in r3, and stores there what the instruction may have changed.
// So every line that the recompiler can write goes through the passes with its registers in locals.
#pragma once
#include "passes/operands.hpp"
#include "passes/translated.hpp"
#include "passes/two_programs.hpp"

#include <algorithm>

namespace nue::legacy::ppc::test {

class EveryInstruction {
public:
    explicit EveryInstruction(Cpu cpu) : cpu_(cpu), profile_(tool::profile(cpu)), wide_(cpu == Cpu::Cell), code_(cpu, kCode) { add_helpers(code_, cpu); }
    Program program() {
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const Op op = Op(n);
            // Special registers are below, by number; a system call and the return from an exception are the bridge's (ways_*).
            if (!profile_.has(tool::info(op).ext) || op == Op::mfspr || op == Op::mtspr || op == Op::sc || op == Op::rfi) continue;
            for (int way = 0; way < 3; ++way)
                for (uint32_t modifiers = 0; modifiers < 4; ++modifiers) {
                    const uint32_t all = tool::info(op).modifiers & (tool::kOe | tool::kRc);
                    if ((modifiers & all) == modifiers && (way == 0 || modifiers == 0 || modifiers == all)) one(op, way, modifiers);
                }
            if (tool::info(op).modifiers & tool::kRcAv) one(op, 0, tool::kRcAv);
        }
        for (const int spr : {1, 9, 256, 273, 914})                     // XER, CTR; VRSAVE; SPRG1, GQR2
            if (spr < 256 || (spr == 256) == wide_) for (const int way : {0, 2}) { function(tool::encode(Op::mfspr, {reg(way, 0), spr}), way); function(tool::encode(Op::mtspr, {spr, reg(way, 0)}), way); }
        return code_.program(kCode);
    }

private:
    static int reg(int way, int slot) { return way == 2 ? 28 + slot : way == 1 ? 6 : 5 + slot; }          // and 9 is for the function itself
    static int fpr(int way, int slot) { return way == 2 ? 28 + slot : way == 1 ? 2 : 1 + slot; }

    static bool addresses(const std::string& name) {                    // rA and rB make an address
        for (const char* prefix : {"l", "st", "psq_", "dcb", "icbi", "dst"}) if (name.rfind(prefix, 0) == 0) return true;
        return false;
    }
    int32_t operand(tool::Field f, Op op, int way) const {
        using tool::Field;
        const std::string name = tool::info(op).name;
        const bool memory = addresses(name);
        switch (f) {
            case Field::rD: case Field::rS: return memory && name.find("mw") == std::string::npos ? (way == 2 ? 28 : 5) : reg(way, 0);
            case Field::rA: case Field::rA_nz: return memory ? 10 : reg(way, 1);
            case Field::rB: return memory ? 11 : reg(way, 2);
            case Field::frD: case Field::frS: return fpr(way, 0);
            case Field::frA: return fpr(way, 1);
            case Field::frB: return fpr(way, 2);
            case Field::frC: return fpr(way, 3);
            case Field::vD: case Field::vS: return fpr(way, 0);
            case Field::vA: return fpr(way, 1);
            case Field::vB: return fpr(way, 2);
            case Field::vC: return fpr(way, 3);
            case Field::crfD: return way == 2 ? 3 : way == 1 ? 6 : 1;
            case Field::crfS: return 5;
            case Field::crbD: return way == 2 ? 3 * 4 + 1 : way == 1 ? 6 : 6 * 4 + 1;
            case Field::crbA: return way == 1 ? 6 : 5 * 4 + 2;
            case Field::crbB: return way == 1 ? 6 : 7 * 4;
            case Field::simm: return 0x1235;
            case Field::uimm: return 0x9ABC;
            case Field::offset: case Field::ds: case Field::ps_offset: return 16;
            case Field::NB: return 7;
            case Field::tbr: return 268;
            case Field::crm: return op == Op::mtcrf ? 0x5A : 0x10;
            case Field::mtfsf_FM: return 0xFF;
            case Field::mtfsf_IMM: return 1;
            case Field::SH: case Field::SHB: return 5;
            case Field::MB: return way == 1 ? 24 : 3;
            case Field::ME: return way == 1 ? 9 : 28;
            case Field::TO: return 13;
            case Field::mtmsrd_L: case Field::STRM: case Field::vuimm: return 1;
            case Field::MB64: return 7;
            case Field::ME64: return 44;
            case Field::SH64: return 13;
            case Field::vsimm: return -3;
            default: return 0;
        }
    }
    void one(Op op, int way, uint32_t modifiers) {
        if (way == 1 && addresses(tool::info(op).name)) return;         // with an address in it one register cannot be all of them
        int32_t o[6] = {};
        for (size_t k = 0; k < 6; ++k) if (tool::info(op).operands[k] != tool::Field::none) o[k] = operand(tool::info(op).operands[k], op, way);
        function(tool::encode(op, {o[0], o[1], o[2], o[3], o[4], o[5]}, modifiers), way);
    }

    void function(uint32_t word, int way) {
        namespace passes = tool::passes;
        if (!translated(cpu_, word)) return;
        const tool::Insn insn = tool::decode(word, 0x1000, profile_);
        const passes::Touch t = passes::touch(insn, profile_);
        const passes::Regs named = t.read | t.written;
        const bool memory = addresses(tool::info(insn.op).name);
        std::vector<int> gprs, fprs, vrs;
        passes::each(named, [&](uint32_t n) {
            if (n < 32) { if (n != 9 && n != 10 && n != 11 && n != 13 && !(memory && n != insn.rd())) gprs.push_back(int(n)); }
            else if (n < 64) fprs.push_back(int(n - 32));
            else if (n < 96 && wide_) vrs.push_back(int(n - 64));
        });
        if (gprs.size() > 4) gprs.resize(4);                            // lmw and its like: the context shows the others
        std::vector<Word> w;
        const auto offset = [](uint32_t first, size_t slot, uint32_t bytes) { return int(first + slot * bytes); };
        if (way == 2) prologue(w);
        for (size_t k = 0; k < fprs.size(); ++k) {
            if (!wide_) w.push_back(i(Op::psq_l, fprs[k], offset(kFprs, k, 16) + 8, 3, 0, 0));
            w.push_back(i(Op::lfd, fprs[k], offset(kFprs, k, 16), 3));
        }
        for (size_t k = 0; k < vrs.size(); ++k) { w.push_back(li(9, offset(kVectors, k, 16))); w.push_back(i(Op::lvx, vrs[k], 3, 9)); }
        w.push_back(i(Op::lwz, 9, int(kXerWord), 3));
        w.push_back(i(Op::mtspr, 1, 9));
        w.push_back(i(Op::lwz, 9, int(kCrWord), 3));
        w.push_back(i(Op::mtcrf, 0xFF, 9));
        w.push_back(i(load(), 9, int(kCtrWord), 3));
        w.push_back(mtctr(9));
        for (size_t k = 0; k < gprs.size(); ++k) w.push_back(i(load(), gprs[k], offset(kGprs, k, 8), 3));
        if (memory) { w.push_back(i(Op::addi, 10, 3, int(kMemory))); w.push_back(li(11, 32)); }
        w.push_back(raw(word));
        for (size_t k = 0; k < gprs.size(); ++k) w.push_back(i(store(), gprs[k], offset(kOut + kGprs, k, 8), 3));
        if (memory) w.push_back(i(store(), 10, int(kOut + 0x38), 3));
        w.push_back(i(Op::mfcr, 9));                                    // before XER: `mcrxr` moves one into the other
        w.push_back(i(Op::stw, 9, int(kOut + kCrWord), 3));
        w.push_back(i(Op::mfspr, 9, 1));
        w.push_back(i(Op::stw, 9, int(kOut + kXerWord), 3));
        w.push_back(i(Op::mfspr, 9, 9));
        w.push_back(i(store(), 9, int(kOut + kCtrWord), 3));
        for (size_t k = 0; k < fprs.size(); ++k) {
            if (!wide_) w.push_back(i(Op::psq_st, fprs[k], offset(kOut + kFprs, k, 16) + 8, 3, 0, 0));
            w.push_back(i(Op::stfd, fprs[k], offset(kOut + kFprs, k, 16), 3));
        }
        for (size_t k = 0; k < vrs.size(); ++k) { w.push_back(li(9, offset(kOut + kVectors, k, 16))); w.push_back(i(Op::stvx, vrs[k], 3, 9)); }
        if (way == 2) epilogue(w);
        w.push_back(blr());
        code_.function(std::to_string(way) + " " + tool::text(insn), w);
    }

    Op load() const { return wide_ ? Op::ld : Op::lwz; }
    Op store() const { return wide_ ? Op::std : Op::stw; }
    static constexpr int kFrame = 256;
    void prologue(std::vector<Word>& w) const {
        w.push_back(i(wide_ ? Op::stdu : Op::stwu, 1, -kFrame, 1));
        for (int r = 28; r < 32; ++r) w.push_back(i(store(), r, kFrame - 8 * (32 - r), 1));
        w.push_back(i(Op::mfcr, 9));
        w.push_back(i(Op::stw, 9, 8, 1));
        for (int f = 28; f < 32; ++f) {
            w.push_back(i(Op::stfd, f, 0x40 + 16 * (f - 28), 1));
            if (!wide_) w.push_back(i(Op::psq_st, f, 0x48 + 16 * (f - 28), 1, 0, 0));
        }
        if (vectors()) for (int v = 28; v < 32; ++v) { w.push_back(li(9, 0x80 + 16 * (v - 28))); w.push_back(i(Op::stvx, v, 1, 9)); }
    }
    void epilogue(std::vector<Word>& w) const {
        if (vectors()) for (int v = 28; v < 32; ++v) { w.push_back(li(9, 0x80 + 16 * (v - 28))); w.push_back(i(Op::lvx, v, 1, 9)); }
        for (int f = 28; f < 32; ++f) {
            if (!wide_) w.push_back(i(Op::psq_l, f, 0x48 + 16 * (f - 28), 1, 0, 0));
            w.push_back(i(Op::lfd, f, 0x40 + 16 * (f - 28), 1));
        }
        w.push_back(i(Op::lwz, 9, 8, 1));
        w.push_back(i(Op::mtcrf, 0x38, 9));
        for (int r = 28; r < 32; ++r) w.push_back(i(load(), r, kFrame - 8 * (32 - r), 1));
        w.push_back(i(Op::addi, 1, 1, kFrame));
    }
    bool vectors() const { return wide_ && translated(cpu_, tool::encode(Op::stvx, {28, 1, 9})) && translated(cpu_, tool::encode(Op::lvx, {28, 1, 9})); }

    const Cpu cpu_;
    const tool::Profile& profile_;
    const bool wide_;
    Code code_;
};

inline int write_every_guest(int argc, char** argv, Cpu cpu) {
    if (argc != 2) return 2;
    return save_both(EveryInstruction(cpu).program(), argv);
}

}  // namespace nue::legacy::ppc::test
