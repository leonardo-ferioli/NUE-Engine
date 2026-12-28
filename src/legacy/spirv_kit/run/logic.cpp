// Comparisons, bools and the choice between two values.
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::spirv::detail {

bool Machine::logic(const Instruction& in) {
    const auto each = [&](auto f) {
        const uint32_t n = width(in.type);
        const uint32_t *a = arg(in, 1), *b = arg(in, 2);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = f(a[i], b[i]);
        return true;
    };
    const auto with_sign = [&](auto f) { return each([&](uint32_t a, uint32_t b) { return f(int32_t(a), int32_t(b)); }); };
    // An ordered comparison is false when one of the two is no number, an unordered one is true.
    const auto ordered = [&](auto f) { return each([&](uint32_t x, uint32_t y) { const float a = as_float(x), b = as_float(y); return !std::isnan(a) && !std::isnan(b) && f(a, b); }); };
    const auto unordered = [&](auto f) { return each([&](uint32_t x, uint32_t y) { const float a = as_float(x), b = as_float(y); return std::isnan(a) || std::isnan(b) || f(a, b); }); };
    const auto one = [&](auto f) {
        const uint32_t n = width(in.type);
        const uint32_t* a = arg(in, 1);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = f(a[i]);
        return true;
    };
    switch (in.op) {
        case OpIEqual: case OpLogicalEqual: return each([](uint32_t a, uint32_t b) { return a == b; });
        case OpINotEqual: case OpLogicalNotEqual: return each([](uint32_t a, uint32_t b) { return a != b; });
        case OpUGreaterThan: return each([](uint32_t a, uint32_t b) { return a > b; });
        case OpUGreaterThanEqual: return each([](uint32_t a, uint32_t b) { return a >= b; });
        case OpULessThan: return each([](uint32_t a, uint32_t b) { return a < b; });
        case OpULessThanEqual: return each([](uint32_t a, uint32_t b) { return a <= b; });
        case OpSGreaterThan: return with_sign([](int32_t a, int32_t b) { return a > b; });
        case OpSGreaterThanEqual: return with_sign([](int32_t a, int32_t b) { return a >= b; });
        case OpSLessThan: return with_sign([](int32_t a, int32_t b) { return a < b; });
        case OpSLessThanEqual: return with_sign([](int32_t a, int32_t b) { return a <= b; });
        case OpFOrdEqual: return ordered([](float a, float b) { return a == b; });
        case OpFOrdNotEqual: return ordered([](float a, float b) { return a != b; });
        case OpFOrdLessThan: return ordered([](float a, float b) { return a < b; });
        case OpFOrdGreaterThan: return ordered([](float a, float b) { return a > b; });
        case OpFOrdLessThanEqual: return ordered([](float a, float b) { return a <= b; });
        case OpFOrdGreaterThanEqual: return ordered([](float a, float b) { return a >= b; });
        case OpFUnordEqual: return unordered([](float a, float b) { return a == b; });
        case OpFUnordNotEqual: return unordered([](float a, float b) { return a != b; });
        case OpFUnordLessThan: return unordered([](float a, float b) { return a < b; });
        case OpFUnordGreaterThan: return unordered([](float a, float b) { return a > b; });
        case OpFUnordLessThanEqual: return unordered([](float a, float b) { return a <= b; });
        case OpFUnordGreaterThanEqual: return unordered([](float a, float b) { return a >= b; });
        case OpLogicalOr: return each([](uint32_t a, uint32_t b) { return a | b; });
        case OpLogicalAnd: return each([](uint32_t a, uint32_t b) { return a & b; });
        case OpLogicalNot: return one([](uint32_t a) { return a ^ 1; });
        case OpIsNan: return one([](uint32_t a) { return std::isnan(as_float(a)); });
        case OpIsInf: return one([](uint32_t a) { return std::isinf(as_float(a)); });
        case OpAny: case OpAll: {
            const uint32_t *a = arg(in, 1), n = width(p_.ids[in.args[0]].type);
            const auto set = [](uint32_t v) { return v != 0; };
            *out(in) = in.op == OpAny ? std::any_of(a, a + n, set) : std::all_of(a, a + n, set);
            return true;
        }
        case OpSelect: {
            const uint32_t *condition = arg(in, 1), *yes = arg(in, 2), *no = arg(in, 3), n = width(in.type);
            const bool one_for_all = width(p_.ids[in.args[0]].type) == 1;
            uint32_t* r = out(in);
            for (uint32_t i = 0; i < n; ++i) r[i] = condition[one_for_all ? 0 : i] ? yes[i] : no[i];
            return true;
        }
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
