// The registers of ld2, ld3, ld4 and st2, st3, st4: memory holds the first lane of each register, then the second of each. The bytes themselves are read and written
// by the caller, 16 at a time, as every other access of recompiled code is (A64_LOAD128 of code.h, which a port may replace).
#pragma once
#include "nue_legacy/arm/a64/simd/lanes.h"

namespace nue::legacy::arm {

// Lane i of register kWhich is lane kOf * i + kWhich of memory. Of the four pieces of memory first two and two are looked at, then the two answers.
template <int kOf, int kWhich, int kPair> constexpr int a64_unzip_at(int i, int all, int used) {
    const int from = i < used ? kOf * i + kWhich : 0;
    return from / (2 * all) == kPair ? from % (2 * all) : 0;
}
template <int kOf, int kWhich> constexpr int a64_unzip_pair_at(int i, int all, int used) { return (i < used ? kOf * i + kWhich : 0) < 2 * all ? i : all + i; }
template <class T, int N, int kOf, int kWhich> A64_FN A64Q a64_unzip(A64Q p, A64Q q = 0, A64Q r = 0, A64Q s = 0) {
    constexpr auto lanes = std::make_integer_sequence<int, kA64All<T>>{};
    const A64Q first = a64_permute<T, kA64All<T>, a64_unzip_at<kOf, kWhich, 0>>(p, q, lanes);
    if constexpr (kOf * N <= 2 * kA64All<T>) return a64_keep<T, N>(a64_lanes<T>(first));
    else return a64_permute<T, N, a64_unzip_pair_at<kOf, kWhich>>(first, a64_permute<T, kA64All<T>, a64_unzip_at<kOf, kWhich, 1>>(r, s, lanes), lanes);
}
// Piece kPiece of memory, 16 bytes: its lane i is the lane kPiece * all + i of all, which stands in the register that remains when that is divided by kOf.
template <int kOf, int kPiece, int kPair> constexpr int a64_zip_at(int i, int all, int) {
    const int at = kPiece * all + i, which = at % kOf, lane = at / kOf;
    return which / 2 == kPair && lane < all ? which % 2 * all + lane : 0;
}
template <int kOf, int kPiece> constexpr int a64_zip_pair_at(int i, int all, int) { return (kPiece * all + i) % kOf < 2 ? i : all + i; }
template <class T, int kOf, int kPiece> A64_FN A64Q a64_zip(A64Q a, A64Q b, A64Q x = 0, A64Q y = 0) {
    constexpr auto lanes = std::make_integer_sequence<int, kA64All<T>>{};
    const A64Q first = a64_permute<T, kA64All<T>, a64_zip_at<kOf, kPiece, 0>>(a, b, lanes);
    if constexpr (kOf == 2) return first;
    else return a64_permute<T, kA64All<T>, a64_zip_pair_at<kOf, kPiece>>(first, a64_permute<T, kA64All<T>, a64_zip_at<kOf, kPiece, 1>>(x, y, lanes), lanes);
}

}  // namespace nue::legacy::arm
