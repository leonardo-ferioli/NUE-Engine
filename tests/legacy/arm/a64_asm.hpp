// A small assembler for the guests of the tests: A64 words at offsets from the start of the image, with labels. The encodings are those of the research notes, checked
// there with a disassembler. Add what a guest needs.
#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace arm_test {

class A64Asm {
public:
    explicit A64Asm(uint32_t base = 0) : base_(base) {}
    uint32_t here() const { return base_ + uint32_t(words_.size()) * 4; }
    void label(const std::string& name) { labels_[name] = here(); }
    uint32_t offset(const std::string& name) const { const auto it = labels_.find(name); if (it == labels_.end()) throw std::runtime_error("no label " + name); return it->second; }
    void word(uint32_t v) { words_.push_back(v); }

    void movz(uint32_t d, uint32_t v, uint32_t h = 0) { word(0xD2800000 | h << 21 | v << 5 | d); }
    void movk(uint32_t d, uint32_t v, uint32_t h) { word(0xF2800000 | h << 21 | v << 5 | d); }
    void mov(uint32_t d, uint32_t m) { word(0xAA0003E0 | m << 16 | d); }
    void add(uint32_t d, uint32_t n, uint32_t v) { word(0x91000000 | v << 10 | n << 5 | d); }                       // immediate, also with sp
    void sub(uint32_t d, uint32_t n, uint32_t v) { word(0xD1000000 | v << 10 | n << 5 | d); }
    void subs(uint32_t d, uint32_t n, uint32_t v) { word(0xF1000000 | v << 10 | n << 5 | d); }
    void add_reg(uint32_t d, uint32_t n, uint32_t m) { word(0x8B000000 | m << 16 | n << 5 | d); }
    void ldr(uint32_t t, uint32_t n, uint32_t o = 0) { word(0xF9400000 | (o / 8) << 10 | n << 5 | t); }
    void str(uint32_t t, uint32_t n, uint32_t o = 0) { word(0xF9000000 | (o / 8) << 10 | n << 5 | t); }
    void ldr_w(uint32_t t, uint32_t n, uint32_t o = 0) { word(0xB9400000 | (o / 4) << 10 | n << 5 | t); }
    void str_w(uint32_t t, uint32_t n, uint32_t o = 0) { word(0xB9000000 | (o / 4) << 10 | n << 5 | t); }
    void stp(uint32_t t, uint32_t u, uint32_t n, int32_t o) { word(0xA9000000 | (uint32_t(o / 8) & 0x7F) << 15 | u << 10 | n << 5 | t); }
    void ldp(uint32_t t, uint32_t u, uint32_t n, int32_t o) { word(0xA9400000 | (uint32_t(o / 8) & 0x7F) << 15 | u << 10 | n << 5 | t); }
    void stp_pre(uint32_t t, uint32_t u, uint32_t n, int32_t o) { word(0xA9800000 | (uint32_t(o / 8) & 0x7F) << 15 | u << 10 | n << 5 | t); }
    void ldp_post(uint32_t t, uint32_t u, uint32_t n, int32_t o) { word(0xA8C00000 | (uint32_t(o / 8) & 0x7F) << 15 | u << 10 | n << 5 | t); }
    void b(const std::string& to) { fix(to, Branch26); word(0x14000000); }
    void bl(const std::string& to) { fix(to, Branch26); word(0x94000000); }
    void b_cond(const std::string& to, uint32_t cond) { fix(to, Branch19); word(0x54000000 | cond); }
    void cbz(uint32_t t, const std::string& to) { fix(to, Branch19); word(0xB4000000 | t); }
    void cbnz(uint32_t t, const std::string& to) { fix(to, Branch19); word(0xB5000000 | t); }
    void adr(uint32_t d, const std::string& to) { fix(to, Adr); word(0x10000000 | d); }
    void adrp(uint32_t d, const std::string& to) { fix(to, Adrp); word(0x90000000 | d); }
    void br(uint32_t n) { word(0xD61F0000 | n << 5); }
    void blr(uint32_t n) { word(0xD63F0000 | n << 5); }
    void ret(uint32_t n = 30) { word(0xD65F0000 | n << 5); }
    void svc(uint32_t n) { word(0xD4000001 | n << 5); }
    void mrs(uint32_t t, uint32_t field) { word(0xD5200000 | field << 5 | t); }                                     // field: nue::legacy::arm::A64Register
    void msr(uint32_t field, uint32_t t) { word(0xD5100000 | field << 5 | t); }
    void nop() { word(0xD503201F); }
    void b_test(uint32_t t, uint32_t bit, bool set, const std::string& to) { fix(to, Branch14); word(0x36000000 | uint32_t(set) << 24 | (bit >> 5) << 31 | (bit & 31) << 19 | t); }      // tbz, tbnz
    void adds_reg(uint32_t d, uint32_t n, uint32_t m) { word(0xAB000000 | m << 16 | n << 5 | d); }
    void adc(uint32_t d, uint32_t n, uint32_t m) { word(0x9A000000 | m << 16 | n << 5 | d); }
    void sub_reg(uint32_t d, uint32_t n, uint32_t m) { word(0xCB000000 | m << 16 | n << 5 | d); }
    void cmp(uint32_t n, uint32_t m) { word(0xEB00001F | m << 16 | n << 5); }
    void cset(uint32_t d, uint32_t cond) { word(0x9A9F07E0 | (cond ^ 1) << 12 | d); }
    void add_lsl(uint32_t d, uint32_t n, uint32_t m, uint32_t by) { word(0x8B000000 | m << 16 | by << 10 | n << 5 | d); }
    void ldr_index(uint32_t t, uint32_t n, uint32_t m) { word(0xF8607800 | m << 16 | n << 5 | t); }                 // ldr xT, [xN, xM, lsl #3]
    void ldr_w_index(uint32_t t, uint32_t n, uint32_t m) { word(0xB8607800 | m << 16 | n << 5 | t); }               // ldr wT, [xN, xM, lsl #2]
    void ldr_lit(uint32_t t, const std::string& from) { fix(from, Branch19); word(0x58000000 | t); }
    void add_page(uint32_t d, uint32_t n, const std::string& to) { fix(to, Low12); word(0x91000000 | n << 5 | d); } // add xD, xN, :lo12:to, behind an adrp
    void ldr_page(uint32_t t, uint32_t n, const std::string& from) { fix(from, Low12Words); word(0xF9400000 | n << 5 | t); }
    void ldaxr(uint32_t t, uint32_t n) { word(0xC85FFC00 | n << 5 | t); }
    void stlxr(uint32_t s, uint32_t t, uint32_t n) { word(0xC800FC00 | s << 16 | n << 5 | t); }
    void ldxr(uint32_t t, uint32_t n) { word(0xC85F7C00 | n << 5 | t); }
    void stxr(uint32_t s, uint32_t t, uint32_t n) { word(0xC8007C00 | s << 16 | n << 5 | t); }
    void ldar(uint32_t t, uint32_t n) { word(0xC8DFFC00 | n << 5 | t); }
    void stlr(uint32_t t, uint32_t n) { word(0xC89FFC00 | n << 5 | t); }
    // A name for a place that is not in this list of words: another segment.
    void place(const std::string& name, uint32_t offset) { labels_[name] = offset; }

    std::vector<uint8_t> finish() {
        for (const Fix& f : fixes_) {
            const uint32_t to = offset(f.name), at = base_ + f.at * 4;
            const uint32_t by = f.kind == Adrp ? uint32_t(int32_t((to & ~0xFFFu) - (at & ~0xFFFu)) >> 12) : to - at;
            uint32_t& w = words_[f.at];
            switch (f.kind) {
                case Branch26: w |= by >> 2 & 0x3FFFFFF; break;
                case Branch19: w |= (by >> 2 & 0x7FFFF) << 5; break;
                case Branch14: w |= (by >> 2 & 0x3FFF) << 5; break;
                case Low12: w |= (to & 0xFFF) << 10; break;
                case Low12Words: w |= (to & 0xFFF) / 8 << 10; break;
                case Adr: case Adrp: w |= (by & 3) << 29 | (by >> 2 & 0x7FFFF) << 5; break;
            }
        }
        fixes_.clear();
        std::vector<uint8_t> bytes;
        for (const uint32_t w : words_) for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(w >> (8 * i)));
        return bytes;
    }
private:
    enum Kind { Branch26, Branch19, Branch14, Low12, Low12Words, Adr, Adrp };
    struct Fix { std::string name; Kind kind; uint32_t at; };
    void fix(const std::string& name, Kind kind) { fixes_.push_back({name, kind, uint32_t(words_.size())}); }
    uint32_t base_;
    std::vector<uint32_t> words_;
    std::map<std::string, uint32_t> labels_;
    std::vector<Fix> fixes_;
};

}  // namespace arm_test
