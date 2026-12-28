// Matrices: their columns one after the other. Sums go from the first term to the last.
#include "run/machine.hpp"

namespace nue::legacy::spirv::detail {

bool Machine::matrix(const Instruction& in) {
    if (in.op != OpTranspose && (in.op < OpMatrixTimesScalar || in.op > OpOuterProduct)) return false;
    const uint32_t *a = arg(in, 1), *b = in.args.size() > 1 ? arg(in, 2) : nullptr;
    uint32_t* r = out(in);
    const auto rows = [&](const Type& t) { return p_.type(t.element).words; };
    // Row `row` of a matrix of so many columns, times a column.
    const auto row_times = [&](const uint32_t* m, uint32_t height, uint32_t columns, uint32_t row, const uint32_t* column) {
        float sum = as_float(m[row]) * as_float(column[0]);
        for (uint32_t c = 1; c < columns; ++c) sum += as_float(m[c * height + row]) * as_float(column[c]);
        return as_bits(sum);
    };
    switch (in.op) {
        case OpTranspose: {
            const Type& t = p_.type_of(in.args[0]);
            const uint32_t height = rows(t);
            for (uint32_t c = 0; c < t.count; ++c) for (uint32_t i = 0; i < height; ++i) r[i * t.count + c] = a[c * height + i];
            return true;
        }
        case OpMatrixTimesScalar: for (uint32_t i = 0; i < width(in.type); ++i) r[i] = as_bits(as_float(a[i]) * as_float(*b)); return true;
        case OpVectorTimesMatrix: {                           // each column of the matrix with the vector
            const Type& t = p_.type_of(in.args[1]);
            const uint32_t height = rows(t);
            for (uint32_t c = 0; c < t.count; ++c) r[c] = row_times(a, 1, height, 0, b + c * height);
            return true;
        }
        case OpMatrixTimesVector: {
            const Type& t = p_.type_of(in.args[0]);
            const uint32_t height = rows(t);
            for (uint32_t i = 0; i < height; ++i) r[i] = row_times(a, height, t.count, i, b);
            return true;
        }
        case OpMatrixTimesMatrix: {
            const Type &t = p_.type_of(in.args[0]), &u = p_.type_of(in.args[1]);
            const uint32_t height = rows(t);
            for (uint32_t c = 0; c < u.count; ++c) for (uint32_t i = 0; i < height; ++i) r[c * height + i] = row_times(a, height, t.count, i, b + c * t.count);
            return true;
        }
        default: {                                            // OpOuterProduct: a column times a row
            const uint32_t height = width(p_.ids[in.args[0]].type), columns = width(p_.ids[in.args[1]].type);
            for (uint32_t c = 0; c < columns; ++c) for (uint32_t i = 0; i < height; ++i) r[c * height + i] = as_bits(as_float(a[i]) * as_float(b[c]));
            return true;
        }
    }
}

}  // namespace nue::legacy::spirv::detail
