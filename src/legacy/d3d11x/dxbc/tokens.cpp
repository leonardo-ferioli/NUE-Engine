// The shader model 4/5 token stream.
#include "dxbc/tokens.hpp"

namespace nue::d3d11x::dxbc {
namespace {

// Numbers (not operands) after the operands of a declaration.
int trailing_words(Op op) {
    switch (op) {
        case Op::dcl_resource: case Op::dcl_uav_typed: case Op::dcl_input_sgv: case Op::dcl_input_siv: case Op::dcl_input_ps_sgv: case Op::dcl_input_ps_siv:
        case Op::dcl_output_sgv: case Op::dcl_output_siv: case Op::dcl_index_range: case Op::dcl_uav_structured: case Op::dcl_resource_structured: case Op::dcl_tgsm_raw: return 1;
        case Op::dcl_tgsm_structured: return 2;
        default: return 0;
    }
}
// Declarations that hold numbers only.
bool numbers_only(Op op) {
    switch (op) {
        case Op::dcl_temps: case Op::dcl_indexable_temp: case Op::dcl_thread_group: case Op::dcl_max_output_vertex_count: case Op::dcl_global_flags:
        case Op::dcl_gs_input_primitive: case Op::dcl_gs_output_topology: return true;
        default: return false;
    }
}

class Reader {
public:
    explicit Reader(std::span<const uint32_t> w) : w_(w) {}
    bool ok() const { return ok_; }
    size_t pos() const { return at_; }
    void limit(size_t end) { end_ = end; }
    void seek(size_t at) { at_ = at; }
    uint32_t next() {
        if (at_ >= end_ || at_ >= w_.size()) { ok_ = false; return 0; }
        return w_[at_++];
    }

    Operand operand(int depth = 0) {
        Operand o;
        const uint32_t t = next();
        if (!ok_ || depth > 3) { ok_ = false; return o; }
        o.type = OperandType(t >> 12 & 0xff);
        const uint32_t count = t & 3;
        o.components = count == 2 ? 4 : uint8_t(count);
        if (count == 3) { ok_ = false; return o; }   // N components: never produced
        if (count == 2) {
            const uint32_t mode = t >> 2 & 3;
            if (mode == 0) { o.mask = uint8_t(t >> 4 & 15); }
            else if (mode == 1) { for (int i = 0; i < 4; ++i) o.swizzle[size_t(i)] = uint8_t(t >> (4 + 2 * i) & 3); }
            else { o.swizzle.fill(uint8_t(t >> 4 & 3)); o.is_select1 = true; }
        } else if (count == 1) { o.mask = 1; o.swizzle.fill(0); }
        for (uint32_t ext = t; ext >> 31 && ok_;) {
            ext = next();
            if ((ext & 0x3f) == 1) { const uint32_t m = ext >> 6 & 0xff; o.negate = m & 1; o.absolute = m & 2; }
        }
        if (o.type == OperandType::Immediate32) {
            for (uint32_t i = 0; i < o.components; ++i) o.immediate[i] = next();
            if (o.components == 1) o.immediate.fill(o.immediate[0]);
            return o;
        }
        if (o.type == OperandType::Immediate64) { ok_ = false; return o; }
        const uint32_t dims = t >> 20 & 3;
        for (uint32_t d = 0; d < dims; ++d) {
            const uint32_t rep = t >> (22 + 3 * d) & 7;
            OperandIndex ix;
            if (rep == 0 || rep == 3) ix.offset = next();
            else if (rep != 2) { ok_ = false; return o; }   // 64-bit indices: never produced
            if (rep == 2 || rep == 3) ix.relative.push_back(operand(depth + 1));
            o.index.push_back(std::move(ix));
        }
        return o;
    }

private:
    std::span<const uint32_t> w_;
    size_t at_ = 0, end_ = SIZE_MAX;
    bool ok_ = true;
};

int8_t signed4(uint32_t v) { return int8_t(int32_t(v << 28) >> 28); }

}  // namespace

ParseResult read_tokens(std::span<const uint32_t> all, Shader& out) {
    const auto fail = [](const char* what, size_t at) { return ParseResult{false, std::string(what) + " at word " + std::to_string(at)}; };
    if (all.size() < 2 || all[1] < 2 || all[1] > all.size()) return fail("bad program length", 0);
    const std::span<const uint32_t> w = all.first(all[1]);
    out.minor = w[0] & 15; out.major = w[0] >> 4 & 15;
    if (w[0] >> 16 > 5) return fail("unknown shader kind", 0);
    out.kind = ShaderKind(w[0] >> 16);
    if (out.major != 4 && out.major != 5) return fail("not shader model 4 or 5", 0);

    for (size_t at = 2; at < w.size();) {
        Instruction in;
        in.token = w[at]; in.offset = uint32_t(at); in.op = Op(w[at] & 0x7ff);
        if (in.op == Op::customdata) {
            if (at + 1 >= w.size() || w[at + 1] < 2 || w[at + 1] > w.size() - at) return fail("bad custom data", at);
            const size_t len = w[at + 1];
            if (w[at] >> 11 == 3) { in.data.assign(w.begin() + ptrdiff_t(at + 2), w.begin() + ptrdiff_t(at + len)); out.instructions.push_back(std::move(in)); }
            else ++out.skipped_blocks;   // comments, debug information, and what console compilers add
            at += len;
            continue;
        }
        const size_t len = w[at] >> 24 & 0x7f;
        if (len == 0 || len > w.size() - at) return fail("bad instruction length", at);
        in.saturate = w[at] >> 13 & 1; in.test_nonzero = w[at] >> 18 & 1;
        Reader r(w);
        r.seek(at + 1); r.limit(at + len);
        for (uint32_t ext = w[at]; ext >> 31 && r.ok();) {
            ext = r.next();
            if ((ext & 0x3f) == 1) in.texel_offset = {signed4(ext >> 9), signed4(ext >> 13), signed4(ext >> 17)};
        }
        const size_t end = at + len;
        const size_t tail = numbers_only(in.op) ? len - 1 : size_t(trailing_words(in.op));
        if (r.pos() + tail > end) return fail("truncated declaration", at);
        while (r.ok() && r.pos() + tail < end) in.operands.push_back(r.operand());
        while (r.ok() && r.pos() < end) in.extra.push_back(r.next());
        if (!r.ok()) return fail("bad operand", at);
        out.instructions.push_back(std::move(in));
        at = end;
    }
    return {true, {}};
}

}  // namespace nue::d3d11x::dxbc
