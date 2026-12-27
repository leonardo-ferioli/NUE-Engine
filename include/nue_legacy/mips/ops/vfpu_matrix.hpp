// Matrices of 2, 3 or 4 vectors. A register named M has its columns here, one named E its rows, so an E is the transposed M: vmmul is told E100 where the assembler writes M100, and gives M100 * M200.
//
// The unit works through a matrix vector by vector, and the prefixes reach only the end: the last vector, or in a product the last number of it.
#pragma once

#include "nue_legacy/mips/ops/vfpu_arithmetic.hpp"
#include "nue_legacy/mips/ops/vfpu_functions.hpp"

namespace nue::legacy::mips::ops::vfpu {

struct Matrix { Lanes v[4]; };
struct MatrixResult {
    Matrix m;
    unsigned last;                                                                      // the vector that `keep` is about; the others are written whole
    uint32_t keep;
    Result vector(unsigned k) const { return {m.v[k], k == last ? keep : 0}; }
};
inline Matrix get_matrix(const AllegrexContext& ctx, unsigned reg, unsigned n) {
    Matrix m = {};
    for (unsigned k = 0; k < n; ++k) m.v[k] = get_register(ctx, vector_of(reg, k), n);
    return m;
}
inline void put_matrix(AllegrexContext& ctx, const MatrixResult& r, unsigned reg, unsigned n) { for (unsigned k = 0; k < n; ++k) put_register(ctx, r.vector(k), vector_of(reg, k), n); }

// Vector a of the result: the products of each vector of s with vector a of t.
inline MatrixResult vmmul(unsigned n, const Matrix& s, const Matrix& t, Prefix p = {}) {
    Matrix d = {};
    for (unsigned a = 0; a < n; ++a) for (unsigned b = 0; b < n; ++b) {
        const bool end = a == n - 1 && b == n - 1;
        d.v[a][b] = end ? dot(source(s.v[b], 4, p.s), source(t.v[a], 4, p.t)) : dot(s.v[b], t.v[a]);
    }
    const Result r = finish(d.v[n - 1], n, for_last_lane(p.d, n));
    d.v[n - 1] = r.d;
    return {d, n - 1, r.keep};
}
// A vector through a matrix of `rows` vectors: vtfm2 to vtfm4, and with `one` the forms that take the last number of the vector for 1 (vhtfm2 to vhtfm4).
inline Result vtfm(unsigned rows, bool one, const Matrix& s, Lanes t, Prefix p = {}) {
    const unsigned given = one ? rows - 1 : rows;
    Lanes whole = t;
    for (unsigned i = given; i < 4; ++i) whole[i] = one && i == given ? 1.0f : 0.0f;
    Lanes d = {0, 0, 0, 0};
    for (unsigned k = 0; k + 1 < rows; ++k) d[k] = dot(s.v[k], whole);
    // With a prefix, the lanes that are not given are constants that it can still change
    if (p.t != kInOrder) {
        uint32_t lanes = 0, constants = 0;
        for (unsigned i = given; i < 4; ++i) {
            lanes |= 3u << 2 * i;
            constants |= constant_word(i, one && i == given ? Constant::one : Constant::zero);
        }
        whole = source(t, 4, rewritten(p.t, lanes, constants));
    }
    d[rows - 1] = dot(source(s.v[rows - 1], 4, p.s), whole);
    return finish(d, rows, for_last_lane(p.d, rows));
}
inline MatrixResult vmscl(unsigned n, const Matrix& s, Lanes t, unsigned row, Prefix p = {}) {
    Matrix d = {};
    for (unsigned k = 0; k + 1 < n; ++k) d.v[k] = product(s.v[k], same(t[0]));
    const Result r = finish(product(source(s.v[n - 1], 4, p.s), scale_of(t[0], row, p.t)), n, p.d);
    d.v[n - 1] = r.d;
    return {d, n - 1, r.keep};
}
inline MatrixResult vmmov(unsigned n, const Matrix& s, Prefix p = {}) {
    Matrix d = s;
    const Result r = finish(source(s.v[n - 1], 4, p.s), n, p.d);
    d.v[n - 1] = r.d;
    return {d, n - 1, r.keep};
}
// The last vector comes from the constants of the s prefix. A d prefix that clamps stops the console; it is left out here.
inline MatrixResult made_matrix(unsigned n, const Matrix& m, uint32_t last, Prefix p) {
    Matrix d = m;
    d.v[n - 1] = source(same(0), 4, rewritten(p.s, kAnyLane, last));
    return {d, n - 1, kept(p.d)};
}
inline MatrixResult vmidt(unsigned n, Prefix p = {}) {
    const Matrix m = {{Lanes{1, 0, 0, 0}, Lanes{0, 1, 0, 0}, Lanes{0, 0, 1, 0}, Lanes{0, 0, 0, 1}}};
    return made_matrix(n, m, identity_word(n - 1), p);
}
inline MatrixResult vmzero(unsigned n, Prefix p = {}) { return made_matrix(n, Matrix{}, constants_word(Constant::zero), p); }
inline MatrixResult vmone(unsigned n, Prefix p = {}) {
    const Matrix m = {{same(1), same(1), same(1), same(1)}};
    return made_matrix(n, m, constants_word(Constant::one), p);
}

}  // namespace nue::legacy::mips::ops::vfpu
