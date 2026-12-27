#include "asm/assemble.hpp"

#include <cstdint>
#include <unordered_map>
#include <utility>

namespace nue::legacy::ppc::tool {
namespace {

struct Form { Op op; uint32_t modifiers; };

// Every mnemonic with every ending it may have. No two instructions of the table share one (tests/legacy/ppc/conformance/assembler.cpp looks at that).
const std::unordered_map<std::string, Form>& forms() {
    static const std::unordered_map<std::string, Form> all = [] {
        constexpr std::pair<uint32_t, const char*> endings[] = {{kOe, "o"}, {kLk, "l"}, {kAa, "a"}, {kRc | kRcAv | kRc128, "."}};      // in the order text() writes them
        std::unordered_map<std::string, Form> m;
        for (size_t n = 1; n < size_t(Op::count); ++n) {
            const OpInfo& o = info(Op(n));
            for (uint32_t chosen = 0; chosen < 16; ++chosen) {
                std::string name = o.name;
                uint32_t modifiers = 0;
                bool has = true;
                for (uint32_t k = 0; k < 4; ++k) {
                    if (!(chosen >> k & 1)) continue;
                    has = has && (o.modifiers & endings[k].first);
                    modifiers |= o.modifiers & endings[k].first;
                    name += endings[k].second;
                }
                if (has) m.emplace(std::move(name), Form{Op(n), modifiers});
            }
        }
        return m;
    }();
    return all;
}

class Reader {
public:
    explicit Reader(std::string_view line) : rest_(line) { blanks(); }
    bool at_end() const { return rest_.empty(); }
    bool take(char c) {
        if (rest_.empty() || rest_.front() != c) return false;
        rest_.remove_prefix(1);
        blanks();
        return true;
    }
    std::string mnemonic() {
        size_t n = 0;
        while (n < rest_.size() && rest_[n] != ' ' && rest_[n] != '\t') ++n;
        std::string m(rest_.substr(0, n));
        rest_.remove_prefix(n);
        blanks();
        return m;
    }
    // Letters and digits up to the next separator, for messages too.
    std::string_view piece() const {
        size_t n = 0;
        while (n < rest_.size() && rest_[n] != ',' && rest_[n] != '(' && rest_[n] != ')' && rest_[n] != ' ' && rest_[n] != '\t') ++n;
        return rest_.substr(0, n);
    }
    // A number behind `prefix`, which is "r", "cr" or nothing.
    bool number(std::string_view prefix, int64_t& value) {
        const std::string_view whole = piece();
        std::string_view p = whole;
        if (p.substr(0, prefix.size()) != prefix) return false;
        p.remove_prefix(prefix.size());
        const bool minus = prefix.empty() && !p.empty() && p.front() == '-';
        if (minus) p.remove_prefix(1);
        const bool hexadecimal = prefix.empty() && p.size() > 2 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X');
        if (hexadecimal) p.remove_prefix(2);
        if (p.empty() || p.size() > 10) return false;
        int64_t v = 0;
        for (const char c : p) {
            int digit;
            if (c >= '0' && c <= '9') digit = c - '0';
            else if (hexadecimal && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
            else if (hexadecimal && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
            else return false;
            v = v * (hexadecimal ? 16 : 10) + digit;
        }
        value = minus ? -v : v;
        rest_.remove_prefix(whole.size());
        blanks();
        return true;
    }
private:
    void blanks() { while (!rest_.empty() && (rest_.front() == ' ' || rest_.front() == '\t' || rest_.front() == '\r' || rest_.front() == '\n')) rest_.remove_prefix(1); }
    std::string_view rest_;
};

const char* prefix(Kind kind) {
    switch (kind) {
        case Kind::Gpr: return "r";
        case Kind::Fpr: return "f";
        case Kind::Vr: return "v";
        case Kind::CrField: return "cr";
        default: return "";
    }
}

// Whether the field can hold the value. The bits a field leaves out (the last two of a branch) have to be 0.
bool fits(const FieldInfo& f, int64_t value) {
    int bits = 0;
    for (const auto& p : f.part) bits += p.last - p.first;
    if (value & ((int64_t(1) << f.shift) - 1)) return false;
    const int64_t unit = int64_t(1) << f.shift, count = int64_t(1) << bits;
    return f.sign ? value >= -(count / 2) * unit && value < count / 2 * unit : value >= 0 && value < count * unit;
}

}  // namespace

bool assemble(std::string_view line, uint32_t address, uint32_t& word, std::string* error) {
    const auto wrong = [&](std::string what) {
        if (error) *error = std::string(line) + ": " + std::move(what);
        return false;
    };
    Reader in(line);
    const std::string mnemonic = in.mnemonic();
    if (mnemonic.empty()) return wrong("no instruction");
    if (mnemonic == ".long") {
        int64_t value = 0;
        if (!in.number("", value) || value < INT32_MIN || value > int64_t(UINT32_MAX)) return wrong("a word of 32 bits is expected");
        if (!in.at_end()) return wrong("something follows the word");
        word = uint32_t(value);
        return true;
    }
    const auto form = forms().find(mnemonic);
    if (form == forms().end()) return wrong("no instruction is called " + mnemonic);
    const OpInfo& o = info(form->second.op);
    int32_t values[6] = {};
    for (size_t k = 0; k < 6 && o.operands[k] != Field::none; ++k) {
        const FieldInfo& f = info(o.operands[k]);
        const bool base = k > 0 && info(o.operands[k - 1]).kind == Kind::Offset && f.kind == Kind::Gpr;      // the register of `offset(rA)`
        if (base ? !in.take('(') : k > 0 && !in.take(',')) return wrong(std::string(f.name) + " is missing");
        const std::string found(in.piece());
        int64_t value = 0;
        if (!in.number(prefix(f.kind), value)) return wrong(std::string(f.name) + " cannot be '" + found + "'");
        if (f.kind == Kind::Branch) {
            if (value < INT32_MIN || value > int64_t(UINT32_MAX)) return wrong("the target is no address");
            value = int32_t(uint32_t(value) - (form->second.modifiers & kAa ? 0 : address));                 // both ends of the address space are close to 0
        }
        if (!fits(f, value)) return wrong(std::string(f.name) + " cannot hold " + found);
        if (base && !in.take(')')) return wrong("a ) is missing");
        values[k] = int32_t(value);
    }
    if (!in.at_end()) return wrong("too many operands");
    word = encode(form->second.op, {values[0], values[1], values[2], values[3], values[4], values[5]}, form->second.modifiers);
    return true;
}

}  // namespace nue::legacy::ppc::tool
