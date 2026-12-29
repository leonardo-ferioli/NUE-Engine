// The test of the tests: one error put into generated code on purpose. A suite that still passes with it would pass with the same error in the emitter.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace a64_suite {

enum : uint32_t { kNoFault, kUpperHalf, kSign, kLane, kFused, kFlag, kCarry, kFaults };
inline const char* fault_name(uint32_t fault) {
    static constexpr const char* kNames[] = {"none", "the upper half of a register keeps what was in it", "a lane with a sign is taken for one without", "the lane beside the one that is named",
                                             "a sum of products is rounded twice", "the overflow flag is not written", "the carry of sbc is the borrow"};
    return fault < kFaults ? kNames[fault] : "?";
}

// One line of a function's text. Whether it changed something.
inline bool plant_line(std::string& line, uint32_t fault) {
    const auto has = [&](std::string_view what) { return line.find(what) != std::string::npos; };
    // The arguments of a call whose '(' is at `open`: where each begins, and last where the ')' is, behind one more place.
    const auto arguments = [&](size_t open, size_t (&at)[6]) {
        size_t count = 0, depth = 0;
        at[count++] = open + 1;
        for (size_t k = open + 1; k < line.size() && count < 6; ++k) {
            const char l = line[k];
            if (l == '(' || l == '<') ++depth;
            else if (l == '>' ) --depth;
            else if (l == ')') { if (!depth) { at[count++] = k + 2; return count; } --depth; }
            else if (l == ',' && !depth) at[count++] = k + 2;
        }
        return size_t(0);
    };
    switch (fault) {
        case kUpperHalf: {                                                                       // of the forms that write 64 bits: c.v[0] = a64_add<uint8_t, 8>(...);
            const size_t to = line.find("c.v["), is = line.find("] = "), end = line.rfind(';');
            if (to == std::string::npos || is == std::string::npos || end == std::string::npos || to > is || !has("a64_")) return false;
            if (!has("int8_t, 8>") && !has("int16_t, 4>") && !has("int32_t, 2>") && !has("float, 2>")) return false;
            const std::string target = line.substr(to, is + 1 - to), value = line.substr(is + 4, end - is - 4);
            line = line.substr(0, to) + target + " = (" + target + " >> 64 << 64) | (" + value + ");" + line.substr(end + 1);
            return true;
        }
        case kSign: {
            bool changed = false;
            if (has("a64_qabs<")) return false;                                                  // for numbers without a sign it does not compile
            for (size_t at = line.find("<int"); at != std::string::npos; at = line.find("<int", at)) line.replace(at, 4, "<uint"), changed = true;
            return changed;
        }
        case kLane: {                                                                            // a64_dup_lane<uint32_t>(c.v[2], 3)
            const size_t call = line.find("a64_dup_lane<"), from = call == std::string::npos ? call : line.find("], ", call), end = from == std::string::npos ? from : line.find(')', from);
            if (end == std::string::npos) return false;
            const unsigned lane = unsigned(std::stoul(line.substr(from + 3, end - from - 3)));
            line.replace(from + 3, end - from - 3, std::to_string(lane ^ 1));
            return true;
        }
        case kFused: {                                                                           // a64_fmla<float, 4>(c, d, n, m), a64_fmadd_s(c, n, m, a)
            const size_t vector = line.find("a64_fmla<"), scalar = line.find("a64_fmadd_"), call = vector != std::string::npos ? vector : scalar;
            const size_t open = call == std::string::npos ? call : line.find('(', call);
            size_t at[6];
            if (open == std::string::npos || arguments(open, at) != 5) return false;
            const auto argument = [&](size_t k) { return line.substr(at[k], at[k + 1] - 2 - at[k]); };
            const std::string shape = line.substr(call + 8, open - call - 8), kind = line.substr(open - 2, 2);
            const std::string text = vector != std::string::npos ? "a64_fadd" + shape + "(c, " + argument(1) + ", a64_fmul" + shape + "(c, " + argument(2) + ", " + argument(3) + "))"
                                                                 : "a64_fadd" + kind + "(c, " + argument(3) + ", a64_fmul" + kind + "(c, " + argument(1) + ", " + argument(2) + "))";
            line = line.substr(0, call) + text + line.substr(at[4] - 1);
            return true;
        }
        case kFlag:
            if (has("if (") || has("else") || line.empty() || line.back() != ';' || (!has("a64_adds<") && !has("a64_subs<") && !has("a64_fcmp"))) return false;
            line += " c.o = 0;";
            return true;
        case kCarry: {
            const size_t minus = line.find("~"), carry = minus == std::string::npos ? minus : line.find("c.c", minus);
            if (carry == std::string::npos) return false;
            line.replace(carry, 3, "!c.c");
            return true;
        }
        default: return false;
    }
}

// Every line of a function, or of a file of functions. How many it changed.
inline size_t plant(std::string& text, uint32_t fault) {
    size_t count = 0;
    std::string out;
    out.reserve(text.size() + text.size() / 8);
    for (size_t at = 0; at < text.size();) {
        const size_t end = text.find('\n', at), stop = end == std::string::npos ? text.size() : end;
        std::string line = text.substr(at, stop - at);
        count += plant_line(line, fault);
        out += line;
        if (end != std::string::npos) out += '\n';
        at = stop + 1;
    }
    text = std::move(out);
    return count;
}

}  // namespace a64_suite
