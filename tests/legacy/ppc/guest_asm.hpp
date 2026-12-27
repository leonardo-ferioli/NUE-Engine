// Guests that the tests write themselves: PowerPC instructions from the recompiler's own table, put into a Program. No toolchain, no console file.
//
//   Code c(Cpu::Gekko, 0x80003100);
//   const uint32_t add = c.function("add", {i(Op::add, 3, 3, 4), blr()});
//   Program p = c.program(add);
#pragma once
#include "isa/isa.hpp"

#include <initializer_list>
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

using tool::Op;
struct Word { uint32_t word; std::string call; };                       // `call`: a function of this guest that the branch goes to, whenever it is written

inline Word i(Op op, std::initializer_list<int32_t> operands, uint32_t modifiers = 0) { return {tool::encode(op, operands, modifiers), ""}; }
template <class... A> inline Word i(Op op, A... operands) { return {tool::encode(op, {int32_t(operands)...}), ""}; }
inline Word raw(uint32_t word) { return {word, ""}; }
inline Word blr() { return raw(0x4E800020); }
inline Word bctr() { return raw(0x4E800420); }
inline Word bctrl() { return raw(0x4E800421); }
inline Word blrl() { return raw(0x4E800021); }
inline Word nop() { return raw(0x60000000); }
inline Word li(int r, int v) { return i(Op::addi, r, 0, v); }
inline Word lis(int r, int v) { return i(Op::addis, r, 0, v); }
inline Word mr(int to, int from) { return i(Op::or_, to, from, from); }
inline Word mflr(int r) { return i(Op::mfspr, r, 8); }
inline Word mtlr(int r) { return i(Op::mtspr, 8, r); }
inline Word mtctr(int r) { return i(Op::mtspr, 9, r); }
inline Word bl(const std::string& function) { return {0x48000001, function}; }
inline Word b(const std::string& function) { return {0x48000000, function}; }
inline Word bc(int bo, int bi, const std::string& function, bool link = false) { return {0x40000000 | uint32_t(bo) << 21 | uint32_t(bi) << 16 | uint32_t(link), function}; }
inline Word bl_words(int words) { return raw(0x48000001 | (uint32_t(words * 4) & 0x03FFFFFC)); }              // to a place inside the function
inline Word bl_to(uint32_t at, uint32_t to) { return raw(0x48000001 | ((to - at) & 0x03FFFFFC)); }
inline Word b_to(int words) { return raw(0x48000000 | (uint32_t(words * 4) & 0x03FFFFFC)); }                    // `words` instructions further
inline Word bc_to(int bo, int bi, int words) { return raw(0x40000000 | uint32_t(bo) << 21 | uint32_t(bi) << 16 | (uint32_t(words * 4) & 0xFFFC)); }
inline Word bne(int words) { return bc_to(4, 2, words); }
inline Word beq(int words) { return bc_to(12, 2, words); }
inline Word bdnz(int words) { return bc_to(16, 0, words); }

class Code {
public:
    Code(Cpu cpu, uint32_t base) : cpu_(cpu), base_(base) {}
    uint32_t here() const { return base_ + uint32_t(words_.size()) * 4; }
    uint32_t function(const std::string& name, const std::vector<Word>& code) {
        const uint32_t at = here();
        starts_.push_back({at, kPpcAbsolute, uint32_t(code.size()) * 4, name});
        words_.insert(words_.end(), code.begin(), code.end());
        return at;
    }
    // The next function starts there: for guests whose configuration names addresses.
    void skip_to(uint32_t address) { while (here() < address) words_.push_back(nop()); }
    const std::vector<FunctionSeed>& functions() const { return starts_; }
    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> all;
        for (size_t k = 0; k < words_.size(); ++k) {
            uint32_t w = words_[k].word;
            if (!words_[k].call.empty()) w |= (address(words_[k].call) - (base_ + uint32_t(k) * 4)) & (w >> 26 == 16 ? 0xFFFCu : 0x03FFFFFCu);
            put(all, w);
        }
        return all;
    }
    uint32_t address(const std::string& name) const {
        for (const FunctionSeed& f : starts_) if (f.name == name) return f.address;
        return 0;
    }
    // The finished program: this code in one section, and data (big-endian words) in another when there is any.
    Program program(uint32_t entry, uint32_t data_address = 0, const std::vector<uint32_t>& data = {}, uint32_t data_size = 0) const {
        Program p;
        p.name = "guest";
        p.cpu = cpu_;
        p.entry = entry;
        p.functions = starts_;
        p.sections.push_back({".text", base_, uint32_t(words_.size()) * 4, true, false, bytes()});
        if (data_address) {
            Section d{".data", data_address, uint32_t(data.size()) * 4, false, true, {}};
            for (const uint32_t w : data) put(d.bytes, w);
            if (data_size > d.size) d.size = data_size;
            p.sections.push_back(std::move(d));
        }
        return p;
    }
private:
    static void put(std::vector<uint8_t>& to, uint32_t w) { for (int s = 24; s >= 0; s -= 8) to.push_back(uint8_t(w >> s)); }
    Cpu cpu_;
    uint32_t base_;
    std::vector<Word> words_;
    std::vector<FunctionSeed> starts_;
};

}  // namespace nue::legacy::ppc::test
