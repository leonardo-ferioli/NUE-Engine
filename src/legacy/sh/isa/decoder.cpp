#include "isa/isa.hpp"

#include <array>
#include <memory>

namespace nue::legacy::sh::isa {

static constexpr Row kRows[] = {
    {"", "", "", 0, 0},
#define X(name, pattern, text, level, flags) {#name, pattern, text, level, uint32_t(flags)},
#include "isa/table.inc"
#undef X
};
static_assert(sizeof kRows / sizeof kRows[0] == size_t(Op::count));

const Row& row(Op op) { return kRows[op < Op::count ? size_t(op) : 0]; }

namespace {

struct Shape { uint16_t mask = 0, value = 0; };
constexpr Shape shape(const char* pattern) {
    Shape s;
    for (unsigned i = 0; i < 16; ++i) {
        s.mask = uint16_t(s.mask << 1 | (pattern[i] == '0' || pattern[i] == '1'));
        s.value = uint16_t(s.value << 1 | (pattern[i] == '1'));
    }
    return s;
}

// One byte for each word: the number of its row. Filled once.
const std::array<uint8_t, 65536>& words() {
    static const std::unique_ptr<const std::array<uint8_t, 65536>> table = [] {
        auto t = std::make_unique<std::array<uint8_t, 65536>>();
        t->fill(0);
        for (size_t r = 1; r < size_t(Op::count); ++r) {
            const Shape s = shape(kRows[r].pattern);
            const uint32_t open = uint16_t(~s.mask);
            for (uint32_t bits = open;; bits = (bits - 1) & open) {        // every way to fill the fields
                (*t)[s.value | bits] = uint8_t(r);
                if (bits == 0) break;
            }
        }
        return t;
    }();
    return *table;
}

unsigned field(const char* pattern, uint16_t word, char letter, bool other = false) {
    unsigned v = 0;
    for (unsigned i = 0; i < 16; ++i) if (pattern[i] == letter || (other && pattern[i] == 'd')) v = v << 1 | (word >> (15 - i) & 1);
    return v;
}
unsigned width(const char* pattern, char letter, bool other = false) {
    unsigned n = 0;
    for (unsigned i = 0; i < 16; ++i) n += pattern[i] == letter || (other && pattern[i] == 'd');
    return n;
}

}  // namespace

Instruction decode(uint32_t address, uint16_t word, Profile profile) {
    Instruction i;
    i.address = address;
    i.word = word;
    const Op op = Op(words()[word]);
    const Row& r = row(op);
    if (op == Op::invalid || r.level > (profile == Profile::sh4 ? 4 : 2)) return i;
    i.op = op;
    i.n = uint8_t(field(r.pattern, word, 'n'));
    i.m = uint8_t(field(r.pattern, word, 'm'));
    i.raw = uint16_t(field(r.pattern, word, 'i', true));
    return i;
}

uint16_t encode(Op op, unsigned n, unsigned m, unsigned raw) {
    const Row& r = row(op);
    if (op == Op::invalid) return 0xFFFF;
    unsigned left_n = width(r.pattern, 'n'), left_m = width(r.pattern, 'm'), left_i = width(r.pattern, 'i', true);
    if ((left_n && n >> left_n) || (left_m && m >> left_m) || (left_i && raw >> left_i)) return 0xFFFF;
    uint16_t word = 0;
    for (unsigned i = 0; i < 16; ++i) {
        unsigned bit = 0;
        switch (r.pattern[i]) {
            case '1': bit = 1; break;
            case 'n': bit = n >> --left_n & 1; break;
            case 'm': bit = m >> --left_m & 1; break;
            case 'i': case 'd': bit = raw >> --left_i & 1; break;
            default: break;
        }
        word = uint16_t(word << 1 | bit);
    }
    return word;
}

uint32_t Instruction::displacement() const {
    switch (op) {
        case Op::mov_w_load_disp: case Op::mov_w_store_disp: case Op::mov_w_load_gbr: case Op::mov_w_store_gbr: case Op::mov_w_pc: return uint32_t(raw) * 2;
        case Op::mov_l_load_disp: case Op::mov_l_store_disp: case Op::mov_l_load_gbr: case Op::mov_l_store_gbr: case Op::mov_l_pc: case Op::mova: return uint32_t(raw) * 4;
        default: return raw;
    }
}

uint32_t Instruction::target_from(uint32_t pc) const {
    switch (op) {
        case Op::bt: case Op::bf: case Op::bt_s: case Op::bf_s: return pc + 4 + uint32_t(int32_t(int8_t(raw)) * 2);
        case Op::bra: case Op::bsr: return pc + 4 + uint32_t(int32_t(raw & 0x800 ? int(raw) - 0x1000 : int(raw)) * 2);
        case Op::mov_w_pc: return pc + 4 + uint32_t(raw) * 2;
        case Op::mov_l_pc: case Op::mova: return ((pc + 4) & ~3u) + uint32_t(raw) * 4;
        default: return 0;
    }
}

}  // namespace nue::legacy::sh::isa
