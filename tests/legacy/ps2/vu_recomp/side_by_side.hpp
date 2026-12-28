// The same program from the same registers and memory, interpreted and translated: everything that the rest of the console can see of a run, put down for both and compared. The truth is the interpreter's
// (nue_legacy_ps2_vu), whose own tests have a console's answers.
#pragma once

#include "../vu/unit_support.hpp"

#include "nue_legacy/mips/host.hpp"

#include <span>
#include <string>
#include <vector>

namespace vu_test {

namespace mips = nue::legacy::mips;

struct Sent {
    uint32_t quadword = 0;
    std::vector<uint8_t> data;                                   // the memory at that moment
    VuRegisters registers;
};
struct Run {
    bool ended = true;                                           // false: over the limit
    std::string message;                                         // and what was said then
    uint32_t cycles = 0, next = 0;
    VuRegisters registers, unit1;                                // unit1: of the unit behind the window of unit 0
    std::vector<uint8_t> data;
    std::vector<Sent> sent;
};

struct Stopped { std::string message; };
[[noreturn]] inline void stop_here(const char* text) { throw Stopped{text}; }

// Two units, one with natives. A start is loaded and run in both
class SideBySide {
public:
    SideBySide(unsigned number, std::span<const VectorUnit::Native> natives) : number_(number), code_(number ? 0x4000 : 0x1000), data_(number ? 0x4000 : 0x1000), other_code_(0x4000), other_data_(0x4000), plain_(number, code_, data_),
                                                                              fast_(number, code_, data_), unit1_(1, other_code_, other_data_) {
        fast_.add_natives(natives);
        registers.vf[0] = unit1.vf[0] = floats(0, 0, 0, 1);
        fast_.met = [this](uint32_t, uint32_t, std::span<const uint8_t>) { ++without_translation; };
        plain_.unit1 = fast_.unit1 = number ? nullptr : &unit1_;
        for (VectorUnit* const u : {&plain_, &fast_}) u->kick = [this, u](uint32_t quadword) { sent_.push_back({quadword, data_, u->registers}); };
        mips::set_fatal_handler(stop_here);
    }
    // Over the end of the memory it goes on at its beginning, as the VIF writes
    void load(Program& p, uint32_t at) {
        const std::vector<uint32_t>& words = p.words();
        for (size_t n = 0; n < words.size(); ++n) std::memcpy(code_.data() + ((at + 4 * n) & (code_.size() - 1)), &words[n], 4);
        changed(at, uint32_t(words.size() * 4));
    }
    void changed(uint32_t at, uint32_t bytes) {
        plain_.code_changed(at, bytes);
        fast_.code_changed(at, bytes);
    }
    std::vector<uint8_t>& code() { return code_; }
    // What a run finds
    VuRegisters registers, unit1;
    std::vector<uint8_t> data;
    uint32_t top = 0x155, itop = 0x2AA;
    unsigned without_translation = 0;

    Run interpreted(uint32_t start, uint32_t limit) { return run(plain_, start, limit); }
    Run translated(uint32_t start, uint32_t limit) { return run(fast_, start, limit); }

private:
    Run run(VectorUnit& u, uint32_t start, uint32_t limit) {
        Run r;
        data_ = data;
        data_.resize(number_ ? 0x4000 : 0x1000);
        unit1_.registers = unit1;
        u.registers = registers;
        u.top = top;
        u.itop = itop;
        sent_.clear();
        try {
            r.cycles = u.run(start, limit);
            r.next = u.next();
        } catch (const Stopped& s) {
            r.ended = false;
            r.message = s.message;
        }
        r.registers = u.registers;
        r.unit1 = unit1_.registers;
        r.data = data_;
        r.sent = sent_;
        return r;
    }
    unsigned number_;
    std::vector<uint8_t> code_, data_, other_code_, other_data_;
    VectorUnit plain_, fast_, unit1_;
    std::vector<Sent> sent_;
};

// The registers that a program can name. The flags, Q and P are those of a program that has ended.
inline bool same_registers(const VuRegisters& a, const VuRegisters& b) { return std::memcmp(a.vf, b.vf, sizeof a.vf) == 0 && std::memcmp(a.vi, b.vi, sizeof a.vi) == 0 && equal(a.acc, b.acc) && a.acc_over == b.acc_over && a.i.u32 == b.i.u32 && a.r == b.r; }
inline bool same_flags(const VuRegisters& a, const VuRegisters& b) { return a.q.u32 == b.q.u32 && a.p.u32 == b.p.u32 && a.status == b.status && a.mac == b.mac && a.clip == b.clip; }

// What is different, or nothing
inline std::string difference(const Run& a, const Run& b) {
    const auto number = [](const char* what, uint64_t x, uint64_t y) { return std::string(what) + " " + std::to_string(x) + " and " + std::to_string(y); };
    const auto registers = [](const VuRegisters& x, const VuRegisters& y) {
        char text[200];
        for (unsigned n = 0; n < 32; ++n) if (!equal(x.vf[n], y.vf[n])) {
            std::snprintf(text, sizeof text, "vf%u %08x %08x %08x %08x and %08x %08x %08x %08x", n, x.vf[n].u32[0], x.vf[n].u32[1], x.vf[n].u32[2], x.vf[n].u32[3], y.vf[n].u32[0], y.vf[n].u32[1], y.vf[n].u32[2], y.vf[n].u32[3]);
            return std::string(text);
        }
        for (unsigned n = 0; n < 16; ++n) if (x.vi[n] != y.vi[n]) {
            std::snprintf(text, sizeof text, "vi%u %04x and %04x", n, x.vi[n], y.vi[n]);
            return std::string(text);
        }
        std::snprintf(text, sizeof text, "acc_over %x %x, i %08x %08x, r %08x %08x, q %08x %08x, p %08x %08x, status %03x %03x, mac %04x %04x, clip %06x %06x", x.acc_over, y.acc_over, x.i.u32, y.i.u32, x.r, y.r, x.q.u32, y.q.u32, x.p.u32, y.p.u32,
                      x.status, y.status, x.mac, y.mac, x.clip, y.clip);
        return std::string(text);
    };
    if (a.ended != b.ended) return "only one of them ended: " + a.message + b.message;
    if (a.message != b.message) return a.message + " and " + b.message;
    if (a.cycles != b.cycles) return number("cycles", a.cycles, b.cycles);
    if (a.next != b.next) return number("next", a.next, b.next);
    if (!same_registers(a.registers, b.registers) || (a.ended && !same_flags(a.registers, b.registers))) return registers(a.registers, b.registers);
    if (!same_registers(a.unit1, b.unit1) || !same_flags(a.unit1, b.unit1)) return "unit 1: " + registers(a.unit1, b.unit1);
    if (a.data != b.data) return "data memory";
    if (a.sent.size() != b.sent.size()) return number("packets", a.sent.size(), b.sent.size());
    for (size_t n = 0; n < a.sent.size(); ++n) {
        if (a.sent[n].quadword != b.sent[n].quadword) return number("quadword of a packet", a.sent[n].quadword, b.sent[n].quadword);
        if (a.sent[n].data != b.sent[n].data) return "data memory as packet " + std::to_string(n) + " begins";
        if (!same_registers(a.sent[n].registers, b.sent[n].registers)) return "as packet " + std::to_string(n) + " begins: " + registers(a.sent[n].registers, b.sent[n].registers);
    }
    return {};
}
#define EXPECT_SAME(plain, fast, what) vu_test::expect_same((plain), (fast), (what), __LINE__)
inline void expect_same(const Run& plain, const Run& fast, const std::string& what, int line) {
    ++nue_test::checks();
    const std::string found = difference(plain, fast);
    if (found.empty()) return;
    ++nue_test::failures();
    std::printf("  FAIL line %d, %s: interpreted and translated: %s\n", line, what.c_str(), found.c_str());
}

}  // namespace vu_test
