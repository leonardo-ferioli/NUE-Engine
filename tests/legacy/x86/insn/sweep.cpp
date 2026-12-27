// Every opcode of one and two bytes, with the prefixes that make another instruction of it. Zydis says which of them exist and what they are, so nothing is left out by
// forgetting it: what the suites do not have is what describe.cpp excludes by name.
#include "forms.hpp"

#include <algorithm>

namespace insn {

// Addresses without a register are inside the window, and multiples of 16.
const Shape kShapeList[] = {
    {0, 0, -1, 0}, {0, 1, -1, 0}, {0, 2, -1, 0}, {0, 3, -1, 0}, {0, 6, -1, 0}, {0, 7, -1, 0},                     // [eax] [ecx] [edx] [ebx] [esi] [edi]
    {0, 5, -1, kRoom + 0x40},                                                                                     // [address]
    {1, 0, -1, 0x10}, {1, 1, -1, 0x7F}, {1, 2, -1, 0xFFFFFFE0}, {1, 3, -1, 0xFFFFFF80}, {1, 5, -1, 0xFFFFFFFC}, {1, 5, -1, 8}, {1, 7, -1, 1},    // a byte of distance
    {2, 5, -1, 0x120}, {2, 1, -1, 0xFFFFFDF8}, {2, 0, -1, 0x34}, {2, 6, -1, 0xFFFFFF00},                              // four bytes, also of a small one
    {0, 4, 0x24, 0}, {1, 4, 0x24, 0x0C}, {2, 4, 0x24, 0x140},                                                       // [esp] [esp + 12] [esp + 320]
    {0, 4, 0x33, 0}, {0, 4, 0x88, 0}, {1, 4, 0xFA, 0x18}, {2, 4, 0x45, 0x40}, {1, 4, 0xAB, 0xFFFFFFF8},                 // [ebx + esi] [eax + ecx * 4] [edx + edi * 8 + 24] [ebp + eax * 2 + 64] [ebx + ebp * 4 - 8]
    {0, 4, 0x5E, 0}, {1, 4, 0x0D, 0x20}, {2, 4, 0x97, 0xFFFFFF00}, {0, 4, 0x0C, 0},                                  // [esi + ebx * 2] [ebp + ecx + 32] [edi + edx * 4 - 256] [esp + ecx]
    {0, 4, 0xB5, kRoom + 0x100}, {0, 4, 0xFD, kRoom + 0x200},                                                         // [esi * 4 + address] [edi * 8 + address]
    {0, 4, 0x21, 0}, {0, 4, 0x25, kRoom + 0x80}, {1, 4, 0xA3, 0x10},                                                  // [ecx] and [address], written longer than they need; [ebx + 16] with a scale and no index
};
const int kShapes = int(sizeof(kShapeList) / sizeof(kShapeList[0]));

Bytes memory_form(int shape, unsigned reg) {
    const Shape& s = kShapeList[shape % kShapes];
    Bytes b{uint8_t(s.mod << 6 | (reg & 7) << 3 | s.rm)};
    if (s.sib >= 0) b.push_back(uint8_t(s.sib));
    const bool no_base = s.mod == 0 && (s.rm == 5 || (s.sib >= 0 && (s.sib & 7) == 5));
    if (s.mod == 1) b.push_back(uint8_t(s.displacement));
    if (s.mod == 2 || no_base) b = b + word_bytes(s.displacement);
    return b;
}

namespace {

bool in(uint32_t v, std::initializer_list<uint32_t> list) { return std::find(list.begin(), list.end(), v) != list.end(); }

class Sweep {
public:
    explicit Sweep(Forms& forms) : forms_(forms) {}

    void opcode(const Bytes& prefix, bool second, uint8_t opcode) {
        op_ = uint32_t(second ? 0x0F00 : 0) | opcode;
        head_ = prefix + (second ? Bytes{0x0F, opcode} : Bytes{opcode});
        plain_ = second ? Bytes{0x0F, opcode} : Bytes{opcode};
        prefixed_ = !prefix.empty();
        locked_ = prefixed_ && prefix[0] == 0xF0;
        bool modrm = false;
        std::set<ZydisMnemonic> names;
        for (unsigned digit = 0; digit < 8; ++digit) {
            for (const uint8_t mod : {0xC0, 0x00}) {
                const Insn i = first(head_ + Bytes{uint8_t(mod | digit << 3)});
                if (!i.valid || !i.has(ZYDIS_ATTRIB_HAS_MODRM)) continue;
                modrm = true;
                names.insert(i.mnemonic());
            }
        }
        if (!modrm) return form({});
        if (op_ >= 0xD8 && op_ <= 0xDF) return x87();
        if (names.size() > 1 || in(op_, {0x80, 0x81, 0x82, 0x83, 0x8F, 0xC0, 0xC1, 0xC6, 0xC7, 0xD0, 0xD1, 0xD2, 0xD3, 0xF6, 0xF7, 0xFE, 0xFF, 0x0FBA, 0x0FC7, 0x0F71, 0x0F72, 0x0F73, 0x0FAE})) return group();
        pairs();
    }

private:
    Forms& forms_;
    Bytes head_, plain_;
    uint32_t op_ = 0, turn_ = 0;                                        // turn_: which registers, shapes and constants are next. Over a suite every one of them comes up
    bool prefixed_ = false, locked_ = false;

    void pairs() {
        const bool all = in(op_, {0x01, 0x03, 0x38, 0x39, 0x88, 0x89, 0x8A, 0x8B, 0x0F28, 0x0F58, 0x0F6F, 0x0FFC}) && !locked_;
        const bool every_shape = in(op_, {0x88, 0x89, 0x8A, 0x8B, 0x8D, 0x0F10, 0x0F11, 0x0F28, 0x0F29, 0x0F6F, 0x0F7F, 0x0FB1});
        const unsigned t = turn_++;
        for (unsigned a = 0; a < 8; ++a) for (unsigned b = 0; b < 8; ++b)
            if (all || b == (3 * a + t) % 8 || (a == t % 8 && b == a)) form({uint8_t(0xC0 | a << 3 | b)});
        for (int n = 0; n < (every_shape ? kShapes : 4); ++n) form(memory_form(every_shape ? n : int(shape_++), (t + unsigned(n)) % 8));
        if (in(op_, {0x0FA4, 0x0FAC, 0x0F70, 0x0FC2, 0x0FC4, 0x0FC5, 0x0FC6}) && !locked_) constants(uint8_t(0xC0 | (t % 8) << 3 | (t + 3) % 8));
    }
    void group() {
        for (unsigned digit = 0; digit < 8; ++digit) {
            const unsigned t = turn_++;
            for (const unsigned r : {t, t + 3, t + 6}) form({uint8_t(0xC0 | digit << 3 | (r & 7))});
            for (int n = 0; n < 3; ++n) form(memory_form(int(shape_++), digit));
            if (in(op_, {0xC0, 0xC1, 0x0FBA, 0x0F71, 0x0F72, 0x0F73})) constants(uint8_t(0xC0 | digit << 3 | (t + 1) % 8));
        }
    }
    void x87() {
        for (unsigned b = 0xC0; b < 0x100; ++b) form({uint8_t(b)});
        for (unsigned digit = 0; digit < 8; ++digit) for (int n = 0; n < 3; ++n) form(memory_form(int(shape_++), digit));
    }

    // Every constant that matters, with one register.
    void constants(uint8_t modrm) {
        static constexpr uint8_t kCounts[] = {0, 1, 2, 4, 7, 8, 9, 15, 16, 17, 24, 31, 32, 33, 63, 64, 255};
        static constexpr uint8_t kOrders[] = {0x00, 0x1B, 0xE4, 0x4E, 0xB1, 0xD8, 0x39, 0x93, 0xFF, 0xAA, 0x55, 0x44, 0xEE, 0x88, 0xDD, 0x72, 0x27, 0xC9, 0x8D, 0x06};
        const Bytes b = head_ + Bytes{modrm};
        if (op_ == 0x0F70 || op_ == 0x0FC6) for (const uint8_t v : kOrders) add(b + Bytes{v});
        else if (op_ == 0x0FC2 || op_ == 0x0FC4 || op_ == 0x0FC5) for (uint8_t v = 0; v < 8; ++v) add(b + Bytes{v});
        else for (const uint8_t v : kCounts) add(b + Bytes{v});
    }

    // An instruction from its opcode and what follows it, up to its constants: each instruction gets the next ones of the list.
    void form(const Bytes& rest) {
        const Insn i = first(head_ + rest);
        if (!i.valid || i.d.length < head_.size() + rest.size()) return;
        Bytes b = head_ + rest;
        b.resize(i.d.length);
        const auto patch = [&](unsigned at, unsigned bits, uint32_t v) { for (unsigned n = 0; n < bits / 8; ++n) b[at + n] = uint8_t(v >> 8 * n); };
        if (rest.empty() && i.d.raw.disp.size == 32) patch(i.d.raw.disp.offset, 32, kRoom + 0x40);      // mov al, [address]
        static constexpr uint32_t kBytes[] = {1, 0, 0x7F, 0x80, 0xFF, 5, 0x1F, 0x11, 0x3C, 0x6E, 10}, kHalves[] = {0x1234, 0xFFFF, 0x8000, 1, 0x7FFF, 0x0100}, kWords[] = {0x12345678, 0xFFFFFFFF, 0x80000000, 1, 0x7FFFFFFF, 0x10000, 0xFFFFFF80};
        for (const auto& c : i.d.raw.imm) {
            if (!c.size || c.is_relative) continue;
            const uint32_t t = constant_++;
            const uint32_t v = op_ == 0x0FC2 ? t % 8 : c.size == 8 ? kBytes[t % 11] : c.size == 16 ? kHalves[t % 6] : kWords[t % 7];
            patch(c.offset, c.size, v);
        }
        add(b);
    }
    void add(const Bytes& b) {
        if (prefixed_ && !locked_) {                                    // a prefix that changes nothing: extra.cpp has some of them
            const Insn with = first(b), without = first(Bytes(b.begin() + ptrdiff_t(head_.size() - plain_.size()), b.end()));
            if (without.valid && with.mnemonic() == without.mnemonic() && with.d.operand_width == without.d.operand_width && with.op[0].size == without.op[0].size) return;
        }
        forms_.add(b);
    }
    uint32_t shape_ = 0, constant_ = 0;
};

}  // namespace

void sweep(Forms& forms) {
    static constexpr uint8_t kNoOpcode[] = {0x0F, 0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0, 0xF2, 0xF3};
    Sweep s(forms);
    std::vector<Bytes> prefixes{{}, {0x66}, {0xF3}};
    if (forms.suite == Suite::Integer) { prefixes.push_back({0xF0}); prefixes.push_back({0xF0, 0x66}); }
    for (const Bytes& prefix : prefixes)
        for (const bool second : {false, true})
            for (unsigned opcode = 0; opcode < 256; ++opcode)
                if (second || std::find(std::begin(kNoOpcode), std::end(kNoOpcode), opcode) == std::end(kNoOpcode)) s.opcode(prefix, second, uint8_t(opcode));
}

}  // namespace insn
