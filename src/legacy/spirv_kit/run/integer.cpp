// Integers of 32 bits, which go round at the ends of their range, and the operations on single bits.
#include "run/machine.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::spirv::detail {

bool Machine::integers(const Instruction& in) {
    const auto each = [&](auto f) {
        const uint32_t n = width(in.type);
        const uint32_t *a = arg(in, 1), *b = arg(in, 2);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = f(a[i], b[i]);
        return true;
    };
    const auto one = [&](auto f) {
        const uint32_t n = width(in.type);
        const uint32_t* a = arg(in, 1);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = f(a[i]);
        return true;
    };
    // By 0 the result is undefined: all bits set, as Direct3D asks of its hardware. Translators divide first and choose afterwards.
    const auto divide = [&](auto f) {
        return each([&](uint32_t a, uint32_t b) {
            if (b) return f(a, b);
            note(in, "by 0");
            return 0xffffffffu;
        });
    };
    const auto divide_signed = [&](auto f) {
        return divide([&](uint32_t a, uint32_t b) {
            if (a != 0x80000000u || b != 0xffffffffu) return uint32_t(f(int32_t(a), int32_t(b)));
            note(in, "-2147483648 by -1");
            return in.op == OpSDiv ? a : 0u;
        });
    };
    const auto shift = [&](auto f) {
        return each([&](uint32_t a, uint32_t b) {
            if (b > 31) note(in, "by " + std::to_string(b));
            return f(a, b & 31);
        });
    };
    switch (in.op) {
        case OpIAdd: return each([](uint32_t a, uint32_t b) { return a + b; });
        case OpISub: return each([](uint32_t a, uint32_t b) { return a - b; });
        case OpIMul: return each([](uint32_t a, uint32_t b) { return a * b; });
        case OpUDiv: return divide([](uint32_t a, uint32_t b) { return a / b; });
        case OpUMod: return divide([](uint32_t a, uint32_t b) { return a % b; });
        case OpSDiv: return divide_signed([](int32_t a, int32_t b) { return a / b; });
        case OpSRem: return divide_signed([](int32_t a, int32_t b) { return a % b; });                                  // the sign of the dividend
        case OpSMod: return divide_signed([](int32_t a, int32_t b) { const int32_t r = a % b; return r && (r < 0) != (b < 0) ? r + b : r; });      // of the divisor
        case OpSNegate: return one([](uint32_t a) { return 0u - a; });
        case OpNot: return one([](uint32_t a) { return ~a; });
        case OpBitwiseAnd: return each([](uint32_t a, uint32_t b) { return a & b; });
        case OpBitwiseOr: return each([](uint32_t a, uint32_t b) { return a | b; });
        case OpBitwiseXor: return each([](uint32_t a, uint32_t b) { return a ^ b; });
        case OpShiftLeftLogical: return shift([](uint32_t a, uint32_t b) { return a << b; });
        case OpShiftRightLogical: return shift([](uint32_t a, uint32_t b) { return a >> b; });
        case OpShiftRightArithmetic: return shift([](uint32_t a, uint32_t b) { return uint32_t(int32_t(a) >> b); });
        default: return false;
    }
}

bool Machine::bits(const Instruction& in) {
    if (in.op < OpBitFieldInsert || in.op > OpBitCount) return false;
    const uint32_t n = width(in.type);
    const uint32_t* a = arg(in, 1);
    uint32_t* r = out(in);
    if (in.op == OpBitCount) { for (uint32_t i = 0; i < n; ++i) r[i] = uint32_t(std::popcount(a[i])); return true; }
    if (in.op == OpBitReverse) {
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t v = 0;
            for (uint32_t b = 0; b < 32; ++b) if (a[i] >> b & 1) v |= 0x80000000u >> b;
            r[i] = v;
        }
        return true;
    }
    const bool insert = in.op == OpBitFieldInsert;
    uint32_t offset = *arg(in, insert ? 3 : 2), count = *arg(in, insert ? 4 : 3);
    if (offset > 32 || count > 32 || offset + count > 32) {
        note(in, std::to_string(count) + " bits from bit " + std::to_string(offset) + " on");
        offset &= 31;
        count = std::min(count & 31, 32 - offset);
    }
    const uint32_t mask = count == 32 ? 0xffffffffu : (1u << count) - 1;      // offset is below 32 when count is not 0
    if (!count) offset = 0;
    if (insert) {
        const uint32_t* from = arg(in, 2);
        for (uint32_t i = 0; i < n; ++i) r[i] = (a[i] & ~(mask << offset)) | (from[i] & mask) << offset;
        return true;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t v = a[i] >> offset & mask;
        r[i] = in.op == OpBitFieldSExtract && count && v >> (count - 1) & 1 ? v | ~mask : v;
    }
    return true;
}

// Results of two words: the low one, and the carry, the borrow or the high one.
bool Machine::wide(const Instruction& in) {
    if (in.op < OpIAddCarry || in.op > OpSMulExtended) return false;
    const uint32_t n = width(in.type) / 2;
    const uint32_t *a = arg(in, 1), *b = arg(in, 2);
    uint32_t* r = out(in);
    for (uint32_t i = 0; i < n; ++i) {
        uint64_t v = 0;
        switch (in.op) {
            case OpIAddCarry: v = uint64_t(a[i]) + b[i]; break;
            case OpISubBorrow: v = uint64_t(uint32_t(a[i] - b[i])) | uint64_t(a[i] < b[i]) << 32; break;
            case OpUMulExtended: v = uint64_t(a[i]) * b[i]; break;
            default: v = uint64_t(int64_t(int32_t(a[i])) * int32_t(b[i])); break;
        }
        r[i] = uint32_t(v);
        r[n + i] = uint32_t(v >> 32);
    }
    return true;
}

}  // namespace nue::legacy::spirv::detail
