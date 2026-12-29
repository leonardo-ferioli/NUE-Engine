// ld1 to ld4 and st1 to st4: several registers at once, single lanes, one lane for a whole register; with and without the base moving on afterwards.
//
// Memory is read and written through the macros of code.h, 16 bytes at a time where there are as many, and a64_unzip and a64_zip put the lanes in their places.
#include "a64/emit/simd/simd.hpp"

namespace nue::legacy::arm::tool::a64::simd {
namespace {

// The address, and after `use` the new base: `bytes` further, or a register further.
template <class Use> void with_base(Writer& w, const Insn& i, uint32_t bytes, bool single, Use use) {
    const uint32_t n = rn(i), m = rm(i);
    const std::string base = w.address(n, 0).text;
    const bool moves = i.bits(23, 23);
    if (single && !moves) return use(base);
    w.line("const uint64_t a = {};", base);
    use(std::string("a"));
    if (moves) w.set_sp(true, n, m == 31 ? fmt::format("a + {}", bytes) : fmt::format("a + {}", w.x(m)));
}
std::string at(const std::string& a, uint32_t offset) { return offset ? fmt::format("{} + {}", a, offset) : a; }

void whole_registers(Writer& w, const Insn& i) {
    struct Form { uint8_t registers, interleaved; };
    static constexpr Form kForms[16] = {{4, 4}, {}, {4, 1}, {}, {3, 3}, {}, {3, 1}, {1, 1}, {2, 2}, {}, {2, 1}};
    const Form f = kForms[i.bits(15, 12)];
    const uint32_t size = i.bits(11, 10), t = rd(i), each = full(i) ? 16 : 8, bytes = f.registers * each;
    if (!f.registers) return w.refuse(i, kReserved);
    if (size == 3 && !full(i) && f.interleaved != 1) return w.refuse(i, kNoPair);
    const bool load = i.bits(22, 22);
    const std::string type = kind(false, size);
    with_base(w, i, bytes, f.registers == 1, [&](const std::string& a) {
        if (f.interleaved == 1) {
            for (uint32_t k = 0; k < f.registers; ++k) {
                if (load) w.line("c.v[{}] = A64_LOAD{}({});", (t + k) & 31, each * 8, at(a, k * each));
                else w.line("A64_STORE{}({}, c.v[{}]);", each * 8, at(a, k * each), (t + k) & 31);
            }
            return;
        }
        static constexpr const char* kPiece[] = {"p", "q", "r", "s"};
        const uint32_t pieces = (bytes + 15) / 16;
        std::string all;
        if (load) {
            for (uint32_t k = 0; k < pieces; ++k) {
                w.line("const auto {} = A64_LOAD{}({});", kPiece[k], bytes - 16 * k < 16 ? 64 : 128, at(a, 16 * k));
                all += (k ? ", " : "") + std::string(kPiece[k]);
            }
            for (uint32_t k = 0; k < f.registers; ++k) w.line("c.v[{}] = a64_unzip<{}, {}, {}, {}>({});", (t + k) & 31, type, each >> size, f.registers, k, all);
        } else {
            for (uint32_t k = 0; k < f.registers; ++k) all += (k ? ", " : "") + v(t + k);
            for (uint32_t k = 0; k < pieces; ++k) w.line("const auto {} = a64_zip<{}, {}, {}>({});", kPiece[k], type, f.registers, k, all);
            for (uint32_t k = 0; k < pieces; ++k) w.line("A64_STORE{}({}, {});", bytes - 16 * k < 16 ? 64 : 128, at(a, 16 * k), kPiece[k]);
        }
    });
}

void single_lanes(Writer& w, const Insn& i) {
    const uint32_t registers = (i.bits(13, 13) << 1 | i.bits(21, 21)) + 1, scale = i.bits(15, 14), low = i.bits(11, 10), t = rd(i), number = i.bits(30, 30) << 3 | i.bits(12, 12) << 2 | low;
    const bool load = i.bits(22, 22), every = scale == 3;
    uint32_t size = scale;
    if (every) {
        if (!load || i.bits(12, 12)) return w.refuse(i, kReserved);
        size = low;
    } else if (scale == 1 && (low & 1)) return w.refuse(i, kReserved);
    else if (scale == 2 && (low & 1)) {
        if (low & 2 || i.bits(12, 12)) return w.refuse(i, kReserved);
        size = 3;
    } else if (scale == 2 && low) return w.refuse(i, kReserved);
    const uint32_t each = 1u << size, lane = number >> size;
    const std::string type = kind(false, size);
    with_base(w, i, registers * each, registers == 1, [&](const std::string& a) {
        for (uint32_t k = 0; k < registers; ++k) {
            const std::string place = at(a, k * each);
            const uint32_t r = (t + k) & 31;
            if (every) w.line("c.v[{}] = a64_dup{}(A64_LOAD{}({}));", r, shape(false, size, (full(i) ? 16 : 8) >> size), 8 * each, place);
            else if (load) w.line("c.v[{0}] = a64_with<{1}>(c.v[{0}], {2}, A64_LOAD{3}({4}));", r, type, lane, 8 * each, place);
            else w.line("A64_STORE{}({}, a64_lane<{}>(c.v[{}], {}));", 8 * each, place, type, r, lane);
        }
    });
}

}  // namespace

bool emit_structures(Writer& w, const Insn& i) {
    using enum A64Op;
    switch (i.op()) {
        case STx_mult_1: case STx_mult_2: case LDx_mult_1: case LDx_mult_2: whole_registers(w, i); return true;
        case ST1_sngl_1: case ST1_sngl_2: case ST2_sngl_1: case ST2_sngl_2: case ST3_sngl_1: case ST3_sngl_2: case ST4_sngl_1: case ST4_sngl_2:
        case LD1_sngl_1: case LD1_sngl_2: case LD2_sngl_1: case LD2_sngl_2: case LD3_sngl_1: case LD3_sngl_2: case LD4_sngl_1: case LD4_sngl_2:
        case LD1R_1: case LD1R_2: case LD2R_1: case LD2R_2: case LD3R_1: case LD3R_2: case LD4R_1: case LD4R_2: single_lanes(w, i); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::arm::tool::a64::simd
