// Determinant and MatrixInverse of GLSL.std.450: by elimination, in double precision, rounded once.
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::spirv::detail {
namespace {

struct Square {
    uint32_t size;
    std::array<std::array<double, 8>, 4> rows{};              // the matrix, and next to it the unit matrix that becomes its inverse

    // Makes the unit matrix of the left half, row by row, and returns the determinant. 0: it cannot be done, and the rows are of no use.
    double eliminate() {
        double determinant = 1;
        for (uint32_t c = 0; c < size; ++c) {
            uint32_t best = c;
            for (uint32_t r = c + 1; r < size; ++r) if (std::fabs(rows[r][c]) > std::fabs(rows[best][c])) best = r;
            if (rows[best][c] == 0) return 0;
            if (best != c) { std::swap(rows[best], rows[c]); determinant = -determinant; }
            const double pivot = rows[c][c];
            determinant *= pivot;
            for (double& v : rows[c]) v /= pivot;
            for (uint32_t r = 0; r < size; ++r) {
                const double factor = rows[r][c];
                if (r != c) for (size_t i = 0; i < rows[r].size(); ++i) rows[r][i] -= factor * rows[c][i];
            }
        }
        return determinant;
    }
};

}  // namespace

bool Machine::extended_matrices(const Instruction& in, uint32_t function) {
    if (function != GDeterminant && function != GMatrixInverse) return false;
    const uint32_t* m = arg(in, 3);
    Square s{p_.type_of(in.args[2]).count};
    for (uint32_t r = 0; r < s.size; ++r) {
        for (uint32_t c = 0; c < s.size; ++c) s.rows[r][c] = as_float(m[c * s.size + r]);
        s.rows[r][s.size + r] = 1;
    }
    const double determinant = s.eliminate();
    uint32_t* to = out(in);
    if (function == GDeterminant) { *to = as_bits(float(determinant)); return true; }
    if (determinant == 0) note(in, "a matrix that has no inverse");
    for (uint32_t c = 0; c < s.size; ++c) for (uint32_t r = 0; r < s.size; ++r) to[c * s.size + r] = as_bits(determinant == 0 ? 0.0f : float(s.rows[r][s.size + c]));
    return true;
}

}  // namespace nue::legacy::spirv::detail
