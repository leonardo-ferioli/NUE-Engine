// Every encoding of Advanced SIMD and crypto: the emitter translates those that are instructions of the Cortex-A57, and refuses the others. What is an instruction is
// asked three times: of the model, of the emitter, and of LLVM's tables, whose count is below. At the end it says which rows of the table nothing here reached.
#include "a64/vector/emitted.hpp"
#include "a64/vector/questions.hpp"
#include "nue_legacy/arm/a64/run.hpp"
#include "nue_legacy/arm/a64/simd.h"
#include "nue_test.h"

#include <map>
#include <set>

using namespace vector_test;
using namespace nue::legacy::arm;
using nue::legacy::arm::tool::a64::A64Op;

static std::set<A64Op> reached;                                             // rows whose instruction some encoding below is, and the guest of `vector` runs

TEST_CASE(every_one) {
    std::map<uint32_t, uint32_t> instructions, wrong;                       // by the first byte
    every_encoding([&](uint32_t word) {
        const bool is = allocated(word);
        const nue::legacy::arm::tool::a64::Insn i = nue::legacy::arm::tool::a64::decode(0x1000, word);
        const Emitted e = emitted(i);
        instructions[word >> 24] += is;
        if (is && i.valid()) reached.insert(i.op());
        // A word with a row that means nothing in this combination of fields is refused by name; one without a row never reaches the emitter.
        const bool right = is ? e.translated() && e.text.find("A64_STOP") == std::string::npos : !e.translated() && (!i.valid() || (e.taken && !e.problem.empty()));
        if (right || ++wrong[word >> 24] > 4) return;
        std::printf("  %08x is %s instruction, and became: %s %s\n", word, is ? "an" : "no", e.taken ? e.text.c_str() : "nothing", e.problem.c_str());
    });
    CHECK(wrong.empty());
    // Of the same words, those that Capstone 5.0.7 (LLVM's tables) reads as instructions, less what came after ARMv8.0: halves, dot products, complex numbers, bfloat16.
    static constexpr struct { uint32_t top, count; } kCounted[] = {
        {0x0C, 150}, {0x0D, 408}, {0x0E, 325}, {0x0F, 912}, {0x2E, 179}, {0x2F, 961}, {0x4C, 168}, {0x4D, 408},
        {0x4E, 395}, {0x4F, 1430}, {0x5E, 116}, {0x5F, 822}, {0x6E, 715}, {0x6F, 1610}, {0x7E, 80}, {0x7F, 1046},
    };
    uint32_t all = 0;
    for (const auto& [top, count] : instructions) all += count;
    CHECK_EQ(all, 9725u);
    for (const auto& [top, count] : kCounted) {
        CHECK_EQ(instructions[top], count);
        if (instructions[top] != count) std::printf("  first byte %02x: %u, and LLVM says %u\n", top, instructions[top], count);
    }
}

// ---- the sixteen instructions that Dynarmic's table does not have: rows of ours, which the emitter knows by their words. Here simd.h is asked itself
template <class T, class F> static U128 with_lanes(bool scalar, bool full, const F& f) {
    if (scalar) return f.template operator()<T, 1>();
    if (full) return f.template operator()<T, int(16 / sizeof(T))>();
    return f.template operator()<T, int(8 / sizeof(T))>();
}
// Calls what the emitter writes for the word. False: another instruction.
static bool without_a_row(A64Context& c, uint32_t word, U128 d, U128 n, U128 m, U128& r) {
    const uint32_t size = bits(word, 23, 22), group = bits(word, 28, 24), op = bits(word, 15, 10);
    const bool scalar = group & 0x10, full = bits(word, 30, 30), other = bits(word, 29, 29);        // other: without a sign
    const auto rounded_shift = [&]<class T, int N>() { return a64_qrshlv<T, N>(c, n, m); };
    if ((group & 0xF) == 0xE && bits(word, 21, 21) && op == 0x17) {
        switch (size << 1 | uint32_t(other)) {
            case 0: r = with_lanes<int8_t>(scalar, full, rounded_shift); break;
            case 1: r = with_lanes<uint8_t>(scalar, full, rounded_shift); break;
            case 2: r = with_lanes<int16_t>(scalar, full, rounded_shift); break;
            case 3: r = with_lanes<uint16_t>(scalar, full, rounded_shift); break;
            case 4: r = with_lanes<int32_t>(scalar, full, rounded_shift); break;
            case 5: r = with_lanes<uint32_t>(scalar, full, rounded_shift); break;
            case 6: r = with_lanes<int64_t>(scalar, full, rounded_shift); break;
            default: r = with_lanes<uint64_t>(scalar, full, rounded_shift); break;
        }
        return true;
    }
    if (group == 0x1F && (op == 0x27 || (op == 0x23 && other))) {
        const uint32_t field = bits(word, 22, 16);
        const auto narrowed = [&]<class S>() {
            using V = std::make_unsigned_t<S>;
            const uint32_t by = 16 * uint32_t(sizeof(S)) - field;
            if (op == 0x23) return a64_qrshrun<V, 1>(c, n, by);
            return other ? a64_qrshrn<V, 1>(c, n, by) : a64_qrshrn<S, 1>(c, n, by);
        };
        r = field < 16 ? narrowed.template operator()<int8_t>() : field < 32 ? narrowed.template operator()<int16_t>() : narrowed.template operator()<int32_t>();
        return true;
    }
    const bool element = (group & 0xF) == 0xF && !other && ((op & 0x3D) == 0x0C || (op & 0x3D) == 0x1C);
    const bool same = (group & 0xF) == 0xE && !other && bits(word, 21, 21) && (op == 0x24 || op == 0x2C || (op == 0x34 && scalar));
    if (!element && !same) return false;
    const auto doubled = [&]<class T>() {
        U128 a = n, b = m;
        if (!scalar && full) a = a64_high(a);
        if (element) b = a64_dup_lane<T>(m, size == 1 ? bits(word, 11, 11) << 2 | bits(word, 21, 20) : bits(word, 11, 11) << 1 | bits(word, 21, 21));
        else if (!scalar && full) b = a64_high(b);
        const bool minus = element ? op & 0x10 : op == 0x2C;
        if (op == 0x34) return a64_qdmull<T, 1>(c, a, b);
        if (scalar) return minus ? a64_qdmlsl<T, 1>(c, d, a, b) : a64_qdmlal<T, 1>(c, d, a, b);
        return minus ? a64_qdmlsl<T>(c, d, a, b) : a64_qdmlal<T>(c, d, a, b);
    };
    r = size == 1 ? doubled.template operator()<int16_t>() : doubled.template operator()<int32_t>();
    return true;
}

TEST_CASE(without_rows) {
    static A64Context c;
    a64_set_fpcr(c, 0);
    uint32_t forms = 0, shown = 0;
    every_encoding([&](uint32_t word) {
        if (!allocated(word)) return;
        U128 nothing;
        if (!without_a_row(c, word, 0, 0, 0, nothing)) return;
        ++forms;
        for (const State& before : questions(word).states) {
            State wanted = before, got = before;
            c.fpsr = uint32_t(before.fpsr);
            without_a_row(c, word, before.v[0], before.v[1], before.v[2], got.v[0]);
            step(word, wanted);
            got.fpsr = c.fpsr;
            if (wanted == got || ++shown > 8) continue;
            std::printf("  %08x\n  asked %s\n  to be %s\n  is    %s\n", word, text(before).c_str(), text(wanted).c_str(), text(got).c_str());
        }
    });
    CHECK_EQ(shown, 0u);
    CHECK_EQ(forms, 22u + 168 + 2 + 12 + 72);                               // sqrshl and uqrshl, the three narrow shifts, sqdmull, and sqdmlal and sqdmlsl with a register and with a lane
}

TEST_CASE(rows) {
    struct Word { uint32_t word; A64Op op; const char* text; };
#define WORD(word, op, text) {word, A64Op::op, text},
    static const Word kWords[] = {
#include "a64/scalar/decode_words.inc"
    };
#undef WORD
    uint32_t rows = 0, newer = 0;
    for (const Word& w : kWords) {
        const uint32_t top = w.word >> 24;
        if ((top & 0x9E) != 0x0E && (top & 0xDE) != 0x5E && top != 0xCE && (top & 0xBE) != 0x0C) continue;
        ++rows;
        const Emitted e = emitted(w.word);
        CHECK(e.taken);
        const bool later = e.problem.find("came with") != std::string::npos;
        const bool right = e.translated() != later && (reached.contains(w.op) || later);                    // the row of a reached one may have words of halves too, and this may be one
        CHECK(right);
        if (!right) std::printf("  %08x %s: %s %s\n", w.word, w.text, e.text.c_str(), e.problem.c_str());
        if (reached.contains(w.op)) continue;
        if (!newer++) std::printf("Rows that no test reaches, all of them refused:\n");
        std::printf("  %08x %-44s %s\n", w.word, w.text, later ? e.problem.substr(e.problem.rfind(": ") + 2).c_str() : "WHY?");
    }
    std::printf("%u rows of Advanced SIMD in the table, %u of them for later processors\n", rows, newer);
    CHECK_EQ(rows, 443u);
    CHECK_EQ(newer, 53u);
}

TEST_MAIN_BEGIN
    RUN(every_one);
    RUN(without_rows);
    RUN(rows);
TEST_MAIN_END
