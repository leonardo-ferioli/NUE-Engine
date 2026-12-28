// Opcode 0x3C of the vector unit: matrices, vectors through a matrix, the products of three and four numbers, vrot. The recompiler's side: emit/vfpu_matrix.cpp, whose head has the map.
#include "vector.hpp"

namespace nue::legacy::mips::interp {

namespace {

using namespace unit;

bool put(AllegrexContext& ctx, const MatrixResult& m, const Fields& r) {
    put_matrix(ctx, m, r.d, r.n);
    return true;
}

}  // namespace

bool vector_matrix(Frame<AllegrexContext>& f) {
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    const Fields r(w);
    const Nearest nearest(ctx);
    const unsigned n = r.n, which = w.bits >> 23 & 7;
    const auto put_vector = [&](const Result& result, unsigned lanes) { put_register(ctx, result, r.d, lanes); return true; };
    switch (which) {
    case 0: return has(kMany, n) && put(ctx, vmmul(n, get_matrix(ctx, r.s, n), get_matrix(ctx, r.t, n), take_prefix(ctx)), r);
    case 1: case 2: case 3: {                                                                      // vtfm2 to vtfm4; with one lane less in the size vhtfm2 to vhtfm4
        const unsigned rows = which + 1;
        if (n != rows && n + 1 != rows) return false;
        return put_vector(vtfm(rows, n < rows, get_matrix(ctx, r.s, rows), get_register(ctx, r.t, rows), take_prefix(ctx)), rows);
    }
    case 4: return has(kMany, n) && put(ctx, vmscl(n, get_matrix(ctx, r.s, n), get_register(ctx, r.t, 1), r.t >> 5, take_prefix(ctx)), r);
    case 5: {
        if (n < 3) return false;
        const Lanes s = get_register(ctx, r.s, n), t = get_register(ctx, r.t, n);
        const Prefix p = take_prefix(ctx);
        return put_vector(n == 3 ? vcrsp(s, t, p) : vqmul(s, t, p), n);
    }
    case 7: break;
    default: return false;
    }
    if (n < 2) return false;
    switch (w.bits >> 21 & 3) {
    case 1: return put_vector(vrot(n, get_register(ctx, r.s, 1), w.bits >> 16 & 31, lane_of(r.s, r.d, n), take_prefix(ctx)), n);
    case 0: break;
    default: return false;
    }
    switch (w.bits >> 16 & 7) {
    case 0: return put(ctx, vmmov(n, get_matrix(ctx, r.s, n), take_prefix(ctx)), r);
    case 3: return put(ctx, vmidt(n, take_prefix(ctx)), r);
    case 6: return put(ctx, vmzero(n, take_prefix(ctx)), r);
    case 7: return put(ctx, vmone(n, take_prefix(ctx)), r);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
