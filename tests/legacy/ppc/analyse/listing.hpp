// Programs written with labels, that the recompiler gets with their symbols or without a single one: the places are known to the test and to nobody else.
//
//   Listing l(Cpu::Gekko);
//   l.function("pick", {i(Op::cmpli, 0, 0, 3, 2), bc(12, 1, "none"), high(4, "table"), ...});
//   l.block("none", {li(3, 0), blr()});                    a place inside the last function
//   l.gap("numbers", {raw(1), raw(2)});                    words between two functions that are no code
//   l.data("table", {address("zero"), address("one")});
//   const Program p = l.program("pick", false);
#pragma once
#include "guest_asm.hpp"

#include <map>
#include <string>
#include <vector>

namespace nue::legacy::ppc::test {

// Words that wait for the address of a label. b, bl and bc of guest_asm.hpp take one as well.
inline Word high(int r, const std::string& label) { return {i(Op::addis, r, 0, 0).word, "ha:" + label}; }               // lis r, label@ha
inline Word upper(int r, const std::string& label) { return {i(Op::addis, r, 0, 0).word, "hi:" + label}; }              // lis r, label@h
inline Word low(int d, int a, const std::string& label) { return {i(Op::addi, d, a, 0).word, "lo:" + label}; }          // addi d, a, label@l
inline Word lower(int d, int s, const std::string& label) { return {i(Op::ori, d, s, 0).word, "lo:" + label}; }         // ori d, s, label@l
inline Word at_label(Op op, int d, int a, const std::string& label) { return {i(op, d, 0, a).word, "lo:" + label}; }    // lwz d, label@l(a)
inline Word by_toc(Op op, int d, const std::string& label) { return {i(op, d, 0, 2).word, "toc:" + label}; }            // lwz d, label@toc(r2)
inline Word address(const std::string& label) { return {0, "=" + label}; }
inline Word offset_from(const std::string& label, const std::string& from) { return {0, label + "-" + from}; }

inline std::vector<Word> join(std::vector<Word> a, const std::vector<Word>& b) { a.insert(a.end(), b.begin(), b.end()); return a; }

// A stack frame of 0x80 bytes, as the compilers of either processor make it.
inline std::vector<Word> enter(Cpu cpu) {
    if (cpu == Cpu::Cell) return {mflr(0), i(Op::std, 0, 16, 1), i(Op::stdu, 1, -0x80, 1)};
    return {i(Op::stwu, 1, -0x80, 1), mflr(0), i(Op::stw, 0, 0x84, 1)};
}
inline std::vector<Word> leave(Cpu cpu) {
    if (cpu == Cpu::Cell) return {i(Op::addi, 1, 1, 0x80), i(Op::ld, 0, 16, 1), mtlr(0), blr()};
    return {i(Op::lwz, 0, 0x84, 1), mtlr(0), i(Op::addi, 1, 1, 0x80), blr()};
}

class Listing {
public:
    explicit Listing(Cpu cpu, uint32_t code = 0x80003100, uint32_t data = 0x80040000) : cpu_(cpu), code_(code), data_(data) {}

    Cpu cpu() const { return cpu_; }
    void function(const std::string& label, const std::vector<Word>& words) { functions_.push_back(label); block(label, words); }
    void block(const std::string& label, const std::vector<Word>& words) {
        labels_[label] = here();
        text_.insert(text_.end(), words.begin(), words.end());
        if (!functions_.empty()) ends_[functions_.back()] = here();
    }
    void gap(const std::string& label, const std::vector<Word>& words) {
        labels_[label] = here();
        text_.insert(text_.end(), words.begin(), words.end());
    }
    void data(const std::string& label, const std::vector<Word>& words) {
        labels_[label] = data_ + uint32_t(values_.size()) * 4;
        values_.insert(values_.end(), words.begin(), words.end());
    }
    // r2 and r13 of the program, as labels of its data.
    void bases(const std::string& r2, const std::string& r13 = "") { r2_ = r2; r13_ = r13; }

    uint32_t here() const { return code_ + uint32_t(text_.size()) * 4; }
    uint32_t operator[](const std::string& label) const { return labels_.at(label); }
    uint32_t end(const std::string& function) const { return ends_.at(function); }          // of its last block
    const std::vector<std::string>& functions() const { return functions_; }

    // `writable`: whether the program may change its data. The code can not be written.
    Program program(const std::string& entry, bool symbols, bool writable = true) const {
        Program p;
        p.name = "guest";
        p.cpu = cpu_;
        p.entry = labels_.at(entry);
        if (!r2_.empty()) p.r2 = labels_.at(r2_);
        if (!r13_.empty()) p.r13 = labels_.at(r13_);
        if (symbols) for (const std::string& f : functions_) p.functions.push_back({labels_.at(f), kPpcAbsolute, ends_.at(f) - labels_.at(f), f});
        p.sections.push_back({".text", code_, uint32_t(text_.size()) * 4, true, false, bytes(text_, code_)});
        if (!values_.empty()) p.sections.push_back({".data", data_, uint32_t(values_.size()) * 4, false, writable, bytes(values_, data_)});
        return p;
    }

private:
    std::vector<uint8_t> bytes(const std::vector<Word>& words, uint32_t base) const {
        std::vector<uint8_t> all;
        for (size_t n = 0; n < words.size(); ++n) {
            const uint32_t w = resolve(words[n], base + uint32_t(n) * 4);
            for (int s = 24; s >= 0; s -= 8) all.push_back(uint8_t(w >> s));
        }
        return all;
    }
    uint32_t resolve(const Word& w, uint32_t at) const {
        const std::string& s = w.call;
        if (s.empty()) return w.word;
        if (s[0] == '=') return labels_.at(s.substr(1));
        if (const size_t minus = s.find('-'); minus != std::string::npos) return labels_.at(s.substr(0, minus)) - labels_.at(s.substr(minus + 1));
        const size_t colon = s.find(':');
        if (colon == std::string::npos) return w.word | ((labels_.at(s) - at) & (w.word >> 26 == 16 ? 0xFFFCu : 0x03FFFFFCu));
        const std::string kind = s.substr(0, colon);
        const uint32_t to = labels_.at(s.substr(colon + 1));
        if (kind == "ha") return w.word | (to + 0x8000u) >> 16;
        if (kind == "hi") return w.word | to >> 16;
        if (kind == "toc") return w.word | ((to - labels_.at(r2_)) & 0xFFFFu);
        return w.word | (to & 0xFFFFu);
    }

    Cpu cpu_;
    uint32_t code_, data_;
    std::string r2_, r13_;
    std::vector<Word> text_, values_;
    std::vector<std::string> functions_;
    std::map<std::string, uint32_t> labels_, ends_;
};

}  // namespace nue::legacy::ppc::test
