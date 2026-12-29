// One slot after the other, each as the values its two units leave behind. A register is not a variable of the shader but four values, the last ones written to it, so a
// program of moves costs nothing and the module has no loads and stores that a driver would have to see through.
#include "vertex/program.hpp"

#include "vertex/arithmetic.hpp"
#include "vertex/finish.hpp"
#include "vertex/layout.hpp"
#include "vertex/program_decode.hpp"

namespace nue::legacy::xbox::gfx::vtx {
namespace {

constexpr uint32_t kConstantRows = 192;
constexpr uint8_t kPosition = 12;                                   // the temporary that is the position output
constexpr uint8_t kFogOutput = 5, kPointSizeOutput = 6;

class ProgramWriter {
public:
    explicit ProgramWriter(Code& code) : c_(code) {
        const Val zero = c_.number(0), one = c_.number(1);
        temporaries_.fill({zero, zero, zero, zero});
        outputs_.fill({zero, zero, zero, one});
        temporaries_[kPosition] = outputs_[0];
    }

    // Everything is read before anything is written. The ILU writes after the MAC.
    void add(const Instruction& i) {
        const Val a = i.reads_a() ? read(i.a, i) : Val(), b = i.reads_b() ? read(i.b, i) : Val(), c = i.reads_c() ? read(i.c, i) : Val();
        const Four mac = i.reads_a() && i.mac != Mac::Arl ? mac_result(i.mac, a, b, c) : Four{};
        const Four ilu = i.ilu != Ilu::Nop ? ilu_result(i.ilu, c) : Four{};
        if (i.mac == Mac::Arl) address_ = address(a[0]);
        write_temporary(i.mac_temporary, i.mac_mask, mac);
        if (!i.output_from_ilu) write_third(i, mac);
        write_temporary(i.ilu_temporary, i.ilu_mask, ilu);
        if (i.output_from_ilu) write_third(i, ilu);
    }

    Results results(const Flags& flags) {
        Results r;
        r.position = join(temporaries_[kPosition]);
        r.depth_divided = true;
        r.diffuse = output(3);
        r.specular = output(4);
        r.fog_distance = outputs_[kFogOutput][0];
        r.point_size = flags.point_parameters ? outputs_[kPointSizeOutput][0] : c_.row(kRowPointSize)[0];
        r.back_diffuse = output(7);
        r.back_specular = output(8);
        for (uint32_t stage = 0; stage < 4; ++stage) r.texture[stage] = output(9 + stage);
        return r;
    }

private:
    Val output(uint32_t n) { return join(outputs_[n]); }

    Val read(const Operand& o, const Instruction& i) {
        Val v;
        switch (o.from) {
            case From::Temporary: v = o.index <= kPosition ? join(temporaries_[o.index]) : c_.number(0, 4); break;
            case From::Input: v = c_.attribute(o.index); break;
            case From::Constant: v = i.relative && address_.code ? constant_at(address_ + c_.integer(o.index)) : constant(o.index); break;
            case From::Nothing: return c_.number(0, 4);
        }
        if (o.swizzle != std::array<uint8_t, 4>{0, 1, 2, 3}) v = pick(v, {o.swizzle[0], o.swizzle[1], o.swizzle[2], o.swizzle[3]});
        return o.negated ? -v : v;
    }

    // A row outside the memory reads as zeros. The program may have written to some rows itself.
    Val constant(uint32_t row) {
        if (row >= kConstantRows) return c_.number(0, 4);
        const auto it = written_.find(row);
        return it == written_.end() ? c_.row(row) : join(it->second);
    }
    Val constant_at(Int row) {
        const Int last = c_.integer(int32_t(kConstantRows) - 1);
        const Cond inside = (row >= c_.integer(0)) & !(row >= c_.integer(int32_t(kConstantRows)));
        Val v = c_.row(select(inside, row, last));
        for (const auto& [n, value] : written_) v = select(row == c_.integer(int32_t(n)), join(value), v);
        return select(inside, v, c_.number(0, 4));
    }

    Four mac_result(Mac op, Val a, Val b, Val c) {
        const auto same = [](Val v) { return Four{v, v, v, v}; };
        switch (op) {
            case Mac::Mov: return parts(a);
            case Mac::Mul: return parts(times(a, b));
            case Mac::Add: return parts(a + c);
            case Mac::Mad: return parts(times(a, b) + c);
            case Mac::Dp3: return same(dot_product(a, b, 3));
            case Mac::Dph: return same(dot_product(a, b, 3, true));
            case Mac::Dp4: return same(dot_product(a, b, 4));
            case Mac::Dst: return {c_.number(1), times(a[1], b[1]), a[2], b[3]};
            case Mac::Min: return parts(smaller(a, b));
            case Mac::Max: return parts(larger(a, b));
            case Mac::Slt: return parts(is_below(a, b));
            case Mac::Sge: return parts(is_not_below(a, b));
            default: return parts(c_.number(0, 4));                 // no other gets here
        }
    }
    Four ilu_result(Ilu op, Val c) {
        const auto same = [](Val v) { return Four{v, v, v, v}; };
        switch (op) {
            case Ilu::Rcp: return same(reciprocal(c[0]));
            case Ilu::Rcc: return same(reciprocal_clamped(c[0]));
            case Ilu::Rsq: return same(reciprocal_root(c[0]));
            case Ilu::Exp: return exponential(c[0]);
            case Ilu::Log: return logarithm_parts(c[0]);
            case Ilu::Lit: return lit(c);
            default: return parts(c);
        }
    }

    static void write(Four& to, uint8_t mask, const Four& from) { for (uint32_t n = 0; n < 4; ++n) if (mask >> n & 1) to[n] = from[n]; }
    void write_temporary(uint8_t index, uint8_t mask, const Four& from) { if (mask && index <= kPosition) write(temporaries_[index], mask, from); }

    void write_third(const Instruction& i, const Four& from) {
        if (!i.output_mask) return;
        if (i.to_constant) {
            if (i.output >= kConstantRows) return;
            auto [it, fresh] = written_.try_emplace(i.output);
            if (fresh) it->second = parts(c_.row(i.output));
            write(it->second, i.output_mask, from);
        } else if (i.output == 0) {
            write(temporaries_[kPosition], i.output_mask, from);
        } else if (i.output == kFogOutput) {
            // The fog output has one component, and takes the first that the mask names.
            for (uint32_t n = 0; n < 4; ++n) if (i.output_mask >> n & 1) { outputs_[kFogOutput][0] = from[n]; break; }
        } else {
            write(outputs_[i.output], i.output_mask, from);
        }
    }

    Code& c_;
    std::array<Four, 13> temporaries_;
    std::array<Four, 16> outputs_;                                  // 1, 2 and 13 to 15 lead nowhere
    std::map<uint32_t, Four> written_;                              // rows of the constants, for the rest of this vertex
    Int address_;                                                   // A0; without a value until something is loaded into it: 0
};

}  // namespace

nue::d3d11x::TranslatedShader program_shader(const Flags& flags, std::span<const uint32_t> words) {
    Code code(kRowsOfProgram, flags.attributes);
    ProgramWriter writer(code);
    for (const Instruction& i : decode_program(words)) writer.add(i);
    finish(code, flags, writer.results(flags));
    return code.finish();
}

}  // namespace nue::legacy::xbox::gfx::vtx
