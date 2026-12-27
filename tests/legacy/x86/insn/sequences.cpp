// Programs of several instructions whose subject is the flags: who sets them, who reads them, and what stands between. The state behind the last instruction is
// compared like that of any other case, so what a flag was is also seen when no instruction read it.
#include "forms.hpp"
#include "input.hpp"

namespace insn {
namespace {

enum : uint32_t { kC = 1, kP = 4, kA = 0x10, kZ = 0x40, kS = 0x80, kO = 0x800, kAll = 0x8D5 };
uint32_t read_by(unsigned condition) {
    static constexpr uint32_t kFlags[] = {kO, kC, kZ, kC | kZ, kS, kP, kS | kO, kZ | kS | kO};
    return kFlags[condition >> 1 & 7];
}
uint8_t modrm(unsigned reg, unsigned rm) { return uint8_t(0xC0 | (reg & 7) << 3 | (rm & 7)); }

}  // namespace

// Sixteen conditions behind everything that compares, with something in between that leaves the flags alone, as jcc over an instruction, setcc and cmovcc.
void add_conditions(Forms& forms) {
    static const struct { Bytes code; uint32_t open; Unit unit; } kCompares[] = {
        {{0x39, 0xC8}, 0, Unit::Plain}, {{0x38, 0xC8}, 0, Unit::Plain}, {{0x66, 0x39, 0xC8}, 0, Unit::Plain},                       // cmp eax, ecx; al, cl; ax, cx
        {{0x85, 0xC8}, kA, Unit::Plain}, {{0x84, 0xC8}, kA, Unit::Plain}, {{0x21, 0xC8}, kA, Unit::Plain},                           // test, test of bytes, and
        {{0x29, 0xC8}, 0, Unit::Plain}, {{0x01, 0xC8}, 0, Unit::Plain}, {{0x19, 0xC8}, 0, Unit::Plain}, {{0x11, 0xC8}, 0, Unit::Plain},      // sub add sbb adc
        {{0x48}, 0, Unit::Plain}, {{0x66, 0x40}, 0, Unit::Plain}, {{0xF7, 0xD9}, 0, Unit::Plain},                                    // dec eax, inc ax, neg ecx
        {{0x83, 0xF8, 0x00}, 0, Unit::Plain}, {{0x3C, 0x80}, 0, Unit::Plain},                                                       // cmp eax, 0; cmp al, 0x80
        {Bytes{0x3B, 0x0D} + word_bytes(kInts + 8), 0, Unit::Plain}, {{0x9E}, 0, Unit::Plain},                                       // cmp ecx, [memory]; sahf
        {{0xDB, 0xF1}, 0, Unit::X87}, {{0xDF, 0xE9}, 0, Unit::X87},                                                                 // fcomi, fucomip
        {{0xD8, 0xD1, 0xDF, 0xE0, 0x9E}, 0, Unit::X87}, {{0xDA, 0xE9, 0xDF, 0xE0, 0x9E}, 0, Unit::X87},                             // fcom, fucompp; fnstsw ax; sahf
        {{0xD8, 0xD9, 0xDF, 0xE0, 0xF6, 0xC4, 0x45}, kA, Unit::X87}, {{0xD9, 0xE4, 0xDF, 0xE0, 0xF6, 0xC4, 0x05}, kA, Unit::X87},   // fcomp, ftst; fnstsw ax; test ah, constant
        {{0x0F, 0x2F, 0xC1}, 0, Unit::Sse}, {{0x0F, 0x2E, 0xC1}, 0, Unit::Sse},                                                     // comiss ucomiss
    };
    static const Bytes kBetween[] = {
        {}, {0xBE, 0x44, 0x33, 0x22, 0x11}, {0x8D, 0x7E, 0x08}, {0x56, 0x5F}, {0x0F, 0xB6, 0xD8}, {0x0F, 0xCB}, {0xF7, 0xD3}, {0x87, 0xDE}, Bytes{0x89, 0x35} + word_bytes(kRoom),
        {0x66, 0x89, 0xF3}, {0x60, 0x61}, {0x9C, 0x58, 0x50, 0x9D},                                                                  // pushad, popad; pushfd, pop eax, push eax, popfd: the last, since it shows all six
    };
    unsigned turn = 0;
    for (const auto& compare : kCompares)
        for (unsigned condition = 0; condition < 16; ++condition)
            for (unsigned n = 0; n < 3; ++n, ++turn) {
                const uint8_t c = uint8_t(condition);
                const Bytes consumers[] = {
                    Bytes{uint8_t(0x70 | c), 0x05, 0xBE, 0x78, 0x56, 0x34, 0x12},                          // j over mov esi, n
                    Bytes{0x0F, uint8_t(0x80 | c), 0x05, 0x00, 0x00, 0x00, 0xBF, 0x01, 0x00, 0x00, 0x00},     // the long form, over mov edi, 1
                    Bytes{0x0F, uint8_t(0x90 | c), 0xC2},                                                     // set dl
                    Bytes{0x0F, uint8_t(0x90 | c), 0x05} + word_bytes(kRoom + 16),
                    Bytes{0x0F, uint8_t(0x40 | c), 0xF9},                                                     // cmov edi, ecx
                    Bytes{0x66, 0x0F, uint8_t(0x40 | c), 0xF9},
                    Bytes{0x0F, uint8_t(0x40 | c), 0x3D} + word_bytes(kInts + 4),
                };
                Case how;
                how.hold[4] = Hold::Stack;
                how.hold[1] = Hold::Accumulator;
                how.plant = Plant::Pool;
                how.unit = compare.unit;
                how.flags = kAll & ~compare.open;
                how.status = compare.unit == Unit::X87;
                how.c1 = 2;
                how.runs = 24;
                const unsigned between = unsigned(sizeof(kBetween) / sizeof(kBetween[0])) - (compare.open ? 1 : 0);
                forms.add(compare.code + kBetween[turn % between] + consumers[(condition + 2 * n + turn / 48) % 7], how);
            }
}

namespace {

// Writes programs whose every flag that is read was defined. `open_`: those that the manual leaves open by now.
class Chain {
public:
    explicit Chain(uint64_t seed) : r_{seed} {}
    Bytes code;
    uint32_t open() const { return open_; }
    void step() { while (!try_step(false)) {} }

private:
    Random r_;
    uint32_t open_ = 0;

    unsigned any_register() { static constexpr uint8_t k[] = {0, 1, 2, 3, 6, 7}; return k[r_.below(6)]; }
    void put(const Bytes& b) { code = code + b; }
    void sets(uint32_t defined, uint32_t left_open) { open_ = (open_ & ~defined) | left_open; }
    bool can_read(uint32_t flags) const { return (open_ & flags) == 0; }

    // An operation on two registers or on a register and memory, in one of three sizes: `opcode` is that of the bytes.
    void sized(Bytes head, uint8_t opcode, unsigned reg, bool memory_too) {
        const unsigned size = r_.below(3);
        if (size == 1) head.insert(head.begin(), 0x66);
        head.push_back(uint8_t(opcode | (size ? 1 : 0)));
        const unsigned r = reg < 8 ? reg : size ? any_register() : r_.below(8);
        if (memory_too && r_.one_in(5)) put(head + Bytes{uint8_t((r & 7) << 3 | 5)} + word_bytes(kInts + 4 * r_.below(16)));
        else put(head + Bytes{modrm(r, size ? any_register() : r_.below(8))});
    }

    bool try_step(bool inside) {
        switch (r_.below(28)) {
        case 0: case 1: case 2: case 3: {                               // add or adc sbb and sub xor cmp, both directions
            const unsigned k = r_.below(8);
            if ((k == 2 || k == 3) && !can_read(kC)) return false;
            sized({}, uint8_t(k << 3 | r_.below(2) << 1), 8, true);
            sets(kAll, k == 1 || k == 4 || k == 6 ? uint32_t(kA) : 0u);
            return true;
        }
        case 4: case 5: {                                               // with a constant
            const unsigned k = r_.below(8);
            if ((k == 2 || k == 3) && !can_read(kC)) return false;
            const bool byte = r_.one_in(3);
            put({uint8_t(byte ? 0x80 : 0x83), modrm(k, byte ? r_.below(8) : any_register()), uint8_t(any_word(r_))});
            sets(kAll, k == 1 || k == 4 || k == 6 ? uint32_t(kA) : 0u);
            return true;
        }
        case 6: case 7: sized({}, 0xFE, r_.below(2), false); sets(kAll & ~kC, 0); return true;                                       // inc dec
        case 8: { const bool neg = r_.one_in(2); sized({}, 0xF6, neg ? 3 : 2, false); if (neg) sets(kAll, 0); return true; }
        case 9: sized({}, 0x84, 8, true); sets(kAll, kA); return true;                                                              // test
        case 10: {                                                      // shl shr sar by a constant
            static constexpr uint8_t kDigits[] = {4, 5, 7};
            const unsigned size = r_.below(3), by = r_.one_in(3) ? 1 : 1 + r_.below((8u << size) - 1);
            put(size == 1 ? Bytes{0x66, 0xC1} : Bytes{uint8_t(size ? 0xC1 : 0xC0)});
            put({modrm(kDigits[r_.below(3)], size ? any_register() : r_.below(8)), uint8_t(by)});
            sets(kAll, by == 1 ? uint32_t(kA) : kA | kO);
            return true;
        }
        case 11: {                                                      // rol ror rcl rcr by a constant
            const unsigned digit = r_.below(4), by = r_.one_in(2) ? 1 : 1 + r_.below(31);
            if (digit >= 2 && !can_read(kC)) return false;
            put({0xC1, modrm(digit, any_register()), uint8_t(by)});
            sets(kC | kO, by == 1 ? 0u : uint32_t(kO));
            return true;
        }
        case 12: {                                                      // by cl: with 0 the flags stay, so what was open may still be
            static constexpr uint8_t kDigits[] = {4, 5, 7};
            put({0xD3, modrm(kDigits[r_.below(3)], any_register())});
            open_ |= kA | kO;
            return true;
        }
        case 13: put({0x0F, 0xAF, modrm(any_register(), any_register())}); sets(kC | kO, kS | kZ | kA | kP); return true;             // imul
        case 14: put({0xF7, modrm(4 + r_.below(2), any_register())}); sets(kC | kO, kS | kZ | kA | kP); return true;
        case 15: case 16: {                                             // what touches no flag
            switch (r_.below(8)) {
            case 0: put({0x89, modrm(any_register(), any_register())}); break;
            case 1: put({0x0F, uint8_t(0xB6 | r_.below(2) | r_.below(2) << 3), modrm(any_register(), r_.below(4))}); break;                 // movzx movsx
            case 2: put({0x8D, uint8_t(any_register() << 3 | 4), uint8_t(r_.below(4) << 6 | any_register() << 3 | any_register())}); break;         // lea r, [r + r * n]
            case 3: put({0x87, modrm(any_register(), any_register())}); break;
            case 4: put({0x0F, uint8_t(0xC8 | any_register())}); break;
            case 5: put({uint8_t(0x98 | r_.below(2))}); break;                                                                             // cwde cdq
            case 6: put({uint8_t(0xB0 | r_.below(8)), uint8_t(r_.word())}); break;
            default: { const unsigned r = any_register(); put({uint8_t(0x50 | r), uint8_t(0x58 | any_register())}); break; }
            }
            return true;
        }
        case 17: {
            const unsigned c = r_.below(16);
            if (!can_read(read_by(c))) return false;
            put({0x0F, uint8_t(0x90 | c), modrm(0, r_.below(8))});
            return true;
        }
        case 18: {
            const unsigned c = r_.below(16);
            if (!can_read(read_by(c))) return false;
            put({0x0F, uint8_t(0x40 | c), modrm(any_register(), any_register())});
            return true;
        }
        case 19:
            if (r_.one_in(2)) { if (!can_read(kAll & ~kO)) return false; put({0x9F}); return true; }                                     // lahf
            put({0x9E});
            sets(kAll & ~kO, 0);
            return true;
        case 20:
            switch (r_.below(4)) {
            case 0: put({0xF8}); sets(kC, 0); return true;
            case 1: put({0xF9}); sets(kC, 0); return true;
            default:
                if (!can_read(kC)) return false;
                put({uint8_t(r_.one_in(2) ? 0xF5 : 0xD6)});                                                                             // cmc salc
                return true;
            }
        case 21: put({0x0F, 0xBA, modrm(4 + r_.below(4), any_register()), uint8_t(r_.below(32))}); sets(kC, kO | kS | kA | kP); return true;   // bt bts btr btc
        case 22: put({0x0F, uint8_t(0xBC | r_.below(2)), modrm(any_register(), any_register())}); sets(kZ, kC | kO | kS | kA | kP); return true;
        case 23:
            if (!can_read(kAll)) return false;
            put({0x9C, uint8_t(0x58 | any_register())});                                                                                // pushfd; pop r
            return true;
        case 24: {                                                      // digits
            if (!can_read(kA | kC)) return false;
            static constexpr uint8_t kOpcodes[] = {0x27, 0x2F, 0x37, 0x3F};
            const unsigned k = r_.below(4);
            put({kOpcodes[k]});
            sets(kAll, k < 2 ? uint32_t(kO) : kO | kS | kZ | kP);
            return true;
        }
        case 25: {                                                      // shld shrd
            const unsigned by = r_.one_in(3) ? 1 : 1 + r_.below(31);
            put({0x0F, uint8_t(r_.one_in(2) ? 0xA4 : 0xAC), modrm(any_register(), any_register()), uint8_t(by)});
            sets(kAll, by == 1 ? uint32_t(kA) : kA | kO);
            return true;
        }
        case 26: sized({0x0F}, r_.one_in(2) ? 0xC0 : 0xB0, 8, false); sets(kAll, 0); return true;                                      // xadd cmpxchg
        default: {                                                      // a jump over one of the others: the flags come from two sides
            const unsigned c = r_.below(16);
            if (inside || !can_read(read_by(c))) return false;
            const Bytes before = code;
            const uint32_t was = open_;
            code.clear();
            while (!try_step(true)) {}
            const Bytes over = code;
            code = before + Bytes{uint8_t(0x70 | c), uint8_t(over.size())} + over;
            open_ |= was;
            return true;
        }
        }
    }
};

}  // namespace

void add_flag_chains(Forms& forms) {
    for (unsigned n = 0; n < 900; ++n) {
        Chain chain(1000 + n);
        for (unsigned k = 0; k < 3 + n % 8; ++k) chain.step();
        Case how;
        how.hold[4] = Hold::Stack;
        how.hold[1] = Hold::Count;
        how.plant = Plant::Pool;
        how.flags = kAll & ~chain.open();
        how.runs = 24;
        forms.add(chain.code, how);
    }
}

}  // namespace insn
