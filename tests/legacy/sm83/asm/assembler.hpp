// An assembler for the SM83 inside the tests: guests are text in C++, so the repository holds no ROM and nothing needs a toolchain. Instructions are spelled as isa::text() spells them; numbers are hexadecimal.
//
//   @0:0100               goes on at bank 0, address 0100
//   main:                 a label: a number like any other. A name that is also a register (A, B, HL) will not do
//   LD A,1D               any of the 500. STOP is its opcode alone: write NOP after it
//   JR NZ,main            a relative jump to a label, or a raw byte
//   DB 76,D3,CB           bytes
//   DW one,two            16-bit words, low byte first
//   ; the rest of a line is a comment
//
//   const std::vector<uint8_t> rom = make_rom(source, 4);     4 banks of 16 KiB. header(rom, ...) adds what a cartridge has at 0100
#pragma once

#include "isa/isa.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace nue::legacy::sm83::test {

class Assembler {
public:
    explicit Assembler(unsigned banks) : rom_(size_t(banks) * 0x4000) {
        for (unsigned op = 0; op < 0x200; ++op) {
            const std::string t = isa::text(op);
            if (t.empty()) continue;
            size_t at = std::string::npos;
            unsigned kind = 0;
            for (const char* hole : {"n16", "n8", "e8"}) { ++kind; at = t.find(hole); if (at != std::string::npos) break; }
            if (at == std::string::npos) fixed_[t] = op;
            else holes_.push_back({op, t.substr(0, at), t.substr(at + (kind == 1 ? 3 : 2)), kind});
        }
    }

    void assemble(const std::string& source) {
        for (pass_ = 0; pass_ < 2; ++pass_) {                      // first the labels
            bank_ = 0;
            at_ = 0;
            size_t from = 0;
            while (from < source.size()) {
                size_t to = source.find('\n', from);
                if (to == std::string::npos) to = source.size();
                line(source.substr(from, to - from));
                from = to + 1;
            }
        }
    }
    const std::vector<uint8_t>& rom() const { return rom_; }
    uint16_t label(const std::string& name) const { const auto i = labels_.find(name); if (i == labels_.end()) fail("no label", name); return i->second; }

private:
    struct Hole { unsigned op; std::string before, after; unsigned kind; };          // 1 n16, 2 n8, 3 e8

    [[noreturn]] static void fail(const char* what, const std::string& text) { std::printf("assembler: %s: %s\n", what, text.c_str()); std::exit(1); }
    static std::string trim(const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    }
    bool known(const std::string& t) const { return labels_.count(t) != 0; }
    unsigned value(const std::string& text) const {
        const std::string t = trim(text);
        const auto i = labels_.find(t);
        if (i != labels_.end()) return i->second;
        char* end = nullptr;
        const unsigned long v = std::strtoul(t.c_str(), &end, 16);
        if ((t.empty() || *end) && pass_ == 1) fail("not a number and not a label", t);
        return *end ? 0 : unsigned(v);
    }
    void byte(unsigned v) {
        const size_t at = at_ >= 0x4000 ? size_t(bank_) * 0x4000 + (at_ & 0x3FFF) : at_;
        if (at >= rom_.size()) fail("outside of the ROM", std::to_string(at_));
        rom_[at] = uint8_t(v);
        ++at_;
    }
    void data(const std::string& list, bool words) {
        size_t from = 0;
        for (;;) {
            const size_t to = list.find(',', from);
            const unsigned v = value(list.substr(from, to == std::string::npos ? to : to - from));
            byte(v);
            if (words) byte(v >> 8);
            if (to == std::string::npos) break;
            from = to + 1;
        }
    }
    void line(const std::string& raw) {
        const std::string t = trim(raw.substr(0, raw.find(';')));
        if (t.empty()) return;
        if (t[0] == '@') {
            const size_t colon = t.find(':');
            bank_ = unsigned(std::strtoul(t.c_str() + 1, nullptr, 16));
            at_ = uint16_t(std::strtoul(t.c_str() + colon + 1, nullptr, 16));
            return;
        }
        if (t.back() == ':') { labels_[t.substr(0, t.size() - 1)] = at_; return; }
        if (t.compare(0, 3, "DB ") == 0) return data(t.substr(3), false);
        if (t.compare(0, 3, "DW ") == 0) return data(t.substr(3), true);
        const auto f = fixed_.find(t);
        if (f != fixed_.end()) {
            if (f->second & 0x100) byte(0xCB);
            byte(f->second);
            return;
        }
        const Hole* best = nullptr;                                // the longest text around the operand: LD HL,SP+e8 before LD HL,n16
        std::string operand;
        for (const Hole& h : holes_) {
            if (t.size() <= h.before.size() + h.after.size() || t.compare(0, h.before.size(), h.before) != 0 || t.compare(t.size() - h.after.size(), h.after.size(), h.after) != 0) continue;
            const std::string o = t.substr(h.before.size(), t.size() - h.before.size() - h.after.size());
            static const char* const registers[] = {"A", "B", "C", "D", "E", "H", "L", "(HL)", "SP", "BC", "DE", "HL"};
            bool other = o.find(',') != std::string::npos;          // another instruction, misspelled
            for (const char* r : registers) other = other || o == r;
            if (other) continue;
            if (!best || h.before.size() + h.after.size() > best->before.size() + best->after.size()) { best = &h; operand = o; }
        }
        if (!best) fail("not an instruction", t);
        const unsigned v = value(operand);
        const bool label = known(trim(operand));
        const uint16_t here = at_;
        byte(best->op);
        if (best->kind == 1) { byte(v); byte(v >> 8); }
        else if (best->kind == 2) byte(v);
        else {
            const int distance = int(v) - (int(here) + 2);
            if (label && pass_ == 1 && (distance < -128 || distance > 127)) fail("a relative jump goes too far", t);
            byte(label ? unsigned(distance) : v);
        }
    }

    std::vector<uint8_t> rom_;
    std::map<std::string, unsigned> fixed_;
    std::vector<Hole> holes_;
    std::map<std::string, uint16_t> labels_;
    unsigned bank_ = 0, pass_ = 0;
    uint16_t at_ = 0;
};

inline std::vector<uint8_t> make_rom(const std::string& source, unsigned banks) { Assembler a(banks); a.assemble(source); return a.rom(); }

// The header of a cartridge at 0104 to 014F: title, whether it is for the Color, mapper, sizes, checksums. The place of the maker's logo stays zero: nothing here looks at it.
inline void header(std::vector<uint8_t>& rom, const char* title, uint8_t type, uint8_t ram_code = 0, uint8_t color = 0) {
    for (unsigned i = 0; i < 15 && title[i]; ++i) rom[0x134 + i] = uint8_t(title[i]);
    rom[0x143] = color;
    rom[0x147] = type;
    uint8_t code = 0;
    while ((size_t(0x8000) << code) < rom.size()) ++code;
    rom[0x148] = code;
    rom[0x149] = ram_code;
    uint8_t sum = 0;
    for (unsigned i = 0x134; i <= 0x14C; ++i) sum = uint8_t(sum - rom[i] - 1);
    rom[0x14D] = sum;
    rom[0x14E] = rom[0x14F] = 0;
    uint16_t all = 0;
    for (uint8_t b : rom) all = uint16_t(all + b);
    rom[0x14E] = uint8_t(all >> 8);
    rom[0x14F] = uint8_t(all);
}

}  // namespace nue::legacy::sm83::test
