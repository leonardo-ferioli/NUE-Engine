// A module for the tests of the 64-bit analysis: code from the assembler at 0, tables in read-only memory, pointers in memory that the loader writes.
#pragma once
#include "a64_asm.hpp"
#include "nue_legacy/arm/program.hpp"

#include <algorithm>
#include <utility>

namespace a64_test {
using namespace arm_test;
using namespace nue::legacy::arm;

constexpr uint32_t kRodata = 0x20000, kData = 0x30000;
enum Condition : uint32_t { EQ, NE, HS, LO, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE };

class Guest : public A64Asm {
public:
    Guest() : A64Asm(0) { word(0); word(0); }                                                       // a module begins with its header

    // ---- instructions that the assembler does not have
    void cmp_w(uint32_t n, uint32_t v) { word(0x7100001F | v << 10 | n << 5); }
    void cmp_x(uint32_t n, uint32_t v) { word(0xF100001F | v << 10 | n << 5); }
    void ccmp_w(uint32_t n, uint32_t v, uint32_t nzcv, uint32_t when) { word(0x7A400800 | v << 16 | when << 12 | n << 5 | nzcv); }
    void sub_w(uint32_t d, uint32_t n, uint32_t v) { word(0x51000000 | v << 10 | n << 5 | d); }
    void subs_w(uint32_t d, uint32_t n, uint32_t v) { word(0x71000000 | v << 10 | n << 5 | d); }
    void add_w(uint32_t d, uint32_t n, uint32_t v) { word(0x11000000 | v << 10 | n << 5 | d); }
    void mov_w(uint32_t d, uint32_t m) { word(0x2A0003E0 | m << 16 | d); }
    void movz_w(uint32_t d, uint32_t v) { word(0x52800000 | v << 5 | d); }
    void and_low_w(uint32_t d, uint32_t n, uint32_t bits) { word(0x12000000 | (bits - 1) << 10 | n << 5 | d); }          // and wD, wN, #(1 << bits) - 1
    void csel_w(uint32_t d, uint32_t n, uint32_t m, uint32_t when) { word(0x1A800000 | m << 16 | when << 12 | n << 5 | d); }
    void csel(uint32_t d, uint32_t n, uint32_t m, uint32_t when) { word(0x9A800000 | m << 16 | when << 12 | n << 5 | d); }
    void zero_extended(uint32_t d, uint32_t n) { word(0xD3407C00 | n << 5 | d); }                   // ubfx xD, xN, #0, #32
    void ldrb(uint32_t t, uint32_t n, uint32_t o = 0) { word(0x39400000 | o << 10 | n << 5 | t); }
    void ldrb_x(uint32_t t, uint32_t n, uint32_t m) { word(0x38606800 | m << 16 | n << 5 | t); }    // ldrb wT, [xN, xM]
    void ldrb_w(uint32_t t, uint32_t n, uint32_t m) { word(0x38604800 | m << 16 | n << 5 | t); }    // ldrb wT, [xN, wM, uxtw]
    void ldrh_x(uint32_t t, uint32_t n, uint32_t m) { word(0x78607800 | m << 16 | n << 5 | t); }    // ldrh wT, [xN, xM, lsl #1]
    void ldrh_w(uint32_t t, uint32_t n, uint32_t m) { word(0x78605800 | m << 16 | n << 5 | t); }    // ldrh wT, [xN, wM, uxtw #1]
    void ldrsh_x(uint32_t t, uint32_t n, uint32_t m) { word(0x78A07800 | m << 16 | n << 5 | t); }   // ldrsh xT, [xN, xM, lsl #1]
    void ldrsb_x(uint32_t t, uint32_t n, uint32_t m) { word(0x38A06800 | m << 16 | n << 5 | t); }   // ldrsb xT, [xN, xM]
    void ldrsw_x(uint32_t t, uint32_t n, uint32_t m) { word(0xB8A07800 | m << 16 | n << 5 | t); }   // ldrsw xT, [xN, xM, lsl #2]
    void ldrsw_w(uint32_t t, uint32_t n, uint32_t m) { word(0xB8A05800 | m << 16 | n << 5 | t); }   // ldrsw xT, [xN, wM, uxtw #2]
    void add_sxtb2(uint32_t d, uint32_t n, uint32_t m) { word(0x8B208800 | m << 16 | n << 5 | d); } // add xD, xN, wM, sxtb #2
    void add_sxth2(uint32_t d, uint32_t n, uint32_t m) { word(0x8B20A800 | m << 16 | n << 5 | d); } // add xD, xN, wM, sxth #2
    void brk() { word(0xD4200020); }
    void place_of(uint32_t d, const std::string& to) { adrp(d, to); add_page(d, d, to); }           // adrp and add
    void align(uint32_t to) { while (here() & (to - 1)) nop(); }

    // ---- tables: (entry - base) >> shift in so many bytes. Eight bytes are an address, which the loader writes
    void rodata(const std::string& name, uint32_t bytes, uint32_t shift, const std::string& base, const std::vector<std::string>& entries) {
        while (rodata_.size() % bytes) rodata_.push_back(0);
        place(name, kRodata + uint32_t(rodata_.size()));
        tables_.push_back({1, uint32_t(rodata_.size()), bytes, shift, base, entries});
        rodata_.resize(rodata_.size() + bytes * entries.size());
    }
    void table_here(const std::string& name, uint32_t bytes, uint32_t shift, const std::string& base, const std::vector<std::string>& entries) {
        label(name);
        tables_.push_back({0, here(), bytes, shift, base, entries});
        for (size_t k = 0; k < (bytes * entries.size() + 3) / 4; ++k) word(0);
    }
    void pointers(const std::string& name, const std::vector<std::string>& entries) {
        place(name, kData + uint32_t(data_.size()));
        for (const std::string& e : entries) { pointers_.push_back({kData + uint32_t(data_.size()), e}); data_.resize(data_.size() + 8); }
    }
    void imported(const std::string& slot, const std::string& what) {                               // a pointer that the loader fills with something of another module
        place(slot, kData + uint32_t(data_.size()));
        imports_.push_back({kData + data_.size(), "other", what, false, false});
        data_.resize(data_.size() + 8);
    }
    void stub(const std::string& name, const std::string& slot) {                                   // as linkers write the way to an import
        label(name);
        adrp(16, slot);
        ldr_page(17, 16, slot);
        add_page(16, 16, slot);
        br(17);
    }

    // `functions`: what the module's symbols say, each with the label behind its last word, or "" when they do not say the size.
    Program program(const std::vector<std::pair<std::string, std::string>>& functions = {}, const std::string& name = "test") {
        Program p;
        p.name = name;
        p.isa = Isa::A64;
        p.relocatable = true;
        p.id = {1, 2, 3, 4};
        std::vector<uint8_t> text = finish();
        for (const Table& t : tables_) for (size_t k = 0; k < t.entries.size(); ++k) {
            const int64_t v = (int64_t(offset(t.entries[k])) - offset(t.base)) >> t.shift;
            for (uint32_t b = 0; b < t.bytes; ++b) (t.segment ? rodata_ : text)[t.at + k * t.bytes + b] = uint8_t(v >> (8 * b));
        }
        const auto segment = [&](const char* what, uint32_t at, std::vector<uint8_t> bytes, bool execute, bool write) {
            if (bytes.empty()) return;
            Segment s;
            s.name = what;
            s.address = at;
            s.size = (bytes.size() + 0xFFF) & ~size_t(0xFFF);
            s.execute = execute;
            s.write = write;
            s.bytes = std::move(bytes);
            p.segments.push_back(std::move(s));
        };
        segment(".text", 0, std::move(text), true, false);
        segment(".rodata", kRodata, rodata_, false, false);
        segment(".data", kData, data_, false, true);
        for (const auto& [at, to] : pointers_) p.pointers.push_back({at, offset(to)});
        p.imports = imports_;
        for (const auto& [f, end] : functions) p.functions.push_back({offset(f), end.empty() ? 0 : offset(end) - offset(f), f, false});
        return p;
    }
    std::vector<uint8_t>& rodata_bytes() { return rodata_; }
private:
    struct Table { uint32_t segment, at, bytes, shift; std::string base; std::vector<std::string> entries; };
    std::vector<uint8_t> rodata_, data_;
    std::vector<Table> tables_;
    std::vector<std::pair<uint32_t, std::string>> pointers_;
    std::vector<Import> imports_;
};

}  // namespace a64_test
