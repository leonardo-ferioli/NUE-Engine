#include "isa/opcodes.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::spirv::isa {
namespace {

#define OP(number, name, shape, capability) {number, name, shape, capability},
constexpr OpInfo kOps[] = {
#include "isa/opcodes.inc"
};
#undef OP

struct Name { char kind; uint32_t value; const char* name; };
#define NAME(kind, value, name) {kind, value, name},
constexpr Name kNames[] = {
#include "isa/names.inc"
};
#undef NAME

bool ends_text(uint32_t word) { return !(word & 0xff) || !(word & 0xff00) || !(word & 0xff0000) || !(word & 0xff000000); }

struct Cutter {
    std::span<const uint32_t> in;
    std::vector<Piece>& out;
    uint32_t at = 1;

    uint32_t left() const { return uint32_t(in.size()) - at; }
    bool take(char kind, uint32_t count) {
        if (!count || left() < count) return false;
        out.push_back({kind, at, count});
        at += count;
        return true;
    }
    void rest(char kind) { while (left()) take(kind, 1); }

    // A mask, and the operands that its bits bring along, from the lowest bit up.
    struct Bit { uint32_t bit; char kind; uint32_t count; };
    bool mask(char kind, std::span<const Bit> bits) {
        if (!take(kind, 1)) return false;
        const uint32_t m = in[at - 1];
        for (const Bit& b : bits)
            if (m & b.bit) for (uint32_t i = 0; i < b.count; ++i) if (!take(b.kind, 1)) return false;
        return true;
    }

    bool one(char kind) {
        static constexpr Bit access[] = {{2, 'n', 1}, {8, 'i', 1}, {16, 'i', 1}};
        static constexpr Bit image[] = {{1, 'i', 1}, {2, 'i', 1}, {4, 'i', 2}, {8, 'i', 1}, {16, 'i', 1}, {32, 'i', 1}, {64, 'i', 1}, {128, 'i', 1}, {256, 'i', 1}, {512, 'i', 1}, {1 << 16, 'i', 1}};
        switch (kind) {
            case 's':
                for (uint32_t n = 0; n < left(); ++n) if (ends_text(in[at + n])) return take('s', n + 1);
                return false;
            case 'c': return take('c', left());
            case 'w': return take('n', 1) && take('i', 1);
            case 'W': return take('i', 1) && take('n', 1);
            case 'p': return take('i', 1) && take('i', 1);
            case 'X': case 'D': case 'L': case 'q':          // always the last operand: what follows belongs to it
                if (!take(kind, 1)) return false;
                rest('n');
                return true;
            case 'A': return mask('A', access);
            case 'M': return mask('M', image);
            default: return take(kind, 1);
        }
    }
};

}  // namespace

const OpInfo* find(uint32_t op) {
    const auto it = std::lower_bound(std::begin(kOps), std::end(kOps), op, [](const OpInfo& a, uint32_t b) { return a.number < b; });
    return it != std::end(kOps) && it->number == op ? &*it : nullptr;
}

std::string op_name(uint32_t op) {
    const OpInfo* info = find(op);
    return info ? info->name : "opcode " + std::to_string(op);
}

const char* name_of(char kind, uint32_t value) {
    for (const Name& n : kNames) if (n.kind == kind && n.value == value) return n.name;
    return nullptr;
}

std::string cut(std::span<const uint32_t> instruction, std::vector<Piece>& out) {
    out.clear();
    const OpInfo* info = instruction.empty() ? nullptr : find(instruction[0] & 0xffff);
    if (!info) return "no instruction of a shader";
    Cutter c{instruction, out};
    for (const char* s = info->shape; *s; ++s) {
        const char kind = *s, mark = s[1] == '?' || s[1] == '*' ? s[1] : '\0';
        if (mark) ++s;
        if (mark && !c.left()) continue;
        do {
            if (!c.one(kind)) return kind == 's' ? "a text without an end" : "too few operands";
        } while (mark == '*' && c.left());
    }
    if (c.left()) return "more words than operands";
    return {};
}

std::string read_text(std::span<const uint32_t> words) {
    std::string s;
    for (const uint32_t w : words)
        for (uint32_t i = 0; i < 4; ++i) {
            const char c = char(w >> 8 * i & 0xff);
            if (!c) return s;
            s += c;
        }
    return s;
}

}  // namespace nue::legacy::spirv::isa
