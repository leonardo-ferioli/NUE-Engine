// Vectors, matrices, arrays and structs: taken apart and put together.
#include "kit.hpp"

using namespace kit;

// A matrix of constants, written column by column.
static Id matrix(Shader& s, uint32_t rows, const std::vector<float>& numbers) {
    const Id column = s.t_vec(s.t_float(), rows), type = s.t_mat(column, uint32_t(numbers.size()) / rows);
    Words columns;
    for (size_t i = 0; i < numbers.size(); i += rows) {
        Words parts;
        for (uint32_t r = 0; r < rows; ++r) parts.push_back(s.f32(numbers[i + r]));
        columns.push_back(s.constant(OpConstantComposite, column, parts));
    }
    return s.constant(OpConstantComposite, type, columns);
}

TEST_CASE(swizzles) {
    const auto shuffle = [](const Value& wanted, const Value& a, const Value& b, const Words& parts) {
        return yields(wanted, [&](Shader& s) {
            Words w{s.make(a), s.make(b)};
            w.insert(w.end(), parts.begin(), parts.end());
            return s.op_id(OpVectorShuffle, s.type_of(wanted), w);
        });
    };
    CHECK(shuffle(F(4, 3, 2, 1), F(1, 2, 3, 4), F(5, 6, 7, 8), {3, 2, 1, 0}));
    CHECK(shuffle(F(1, 5, 2, 6), F(1, 2, 3, 4), F(5, 6, 7, 8), {0, 4, 1, 5}));
    CHECK(shuffle(F(3, 3), F(1, 2), F(3, 4, 5), {2, 2}));                                   // the two may differ in length
    CHECK(shuffle(I(9, 0, 7), I(7, 8), I(9, 10), {2, 0xffffffffu, 0}));                     // a component that nobody wants is 0
    // The writer's own shortcuts give the same.
    CHECK(yields(F(2, 9, 4, 3), [](Shader& s) {
        const Id t = s.t_float(), v4 = s.t_vec(t, 4), v = s.make(F(1, 2, 3, 4)), turned = s.shuffle(v4, v, v, 4, {1, 0, 3, 2});
        return s.insert(v4, turned, s.f32(9), 1);
    }));
    CHECK(yields(F(4), [](Shader& s) { const Id v4 = s.t_vec(s.t_float(), 4), v = s.make(F(1, 2, 3, 4)); return s.extract(s.t_float(), s.shuffle(v4, v, v, 4, {1, 0, 3, 2}), 2); }));
}

TEST_CASE(parts) {
    CHECK(yields(F(1, 2, 3, 4), [](Shader& s) { return s.construct(s.t_vec(s.t_float(), 4), {s.make(F(1, 2)), s.f32(3), s.f32(4)}); }));
    CHECK(yields(U(5, 6, 7), [](Shader& s) { return s.op_id(OpCompositeConstruct, s.t_vec(s.t_uint(), 3), {s.u32(5), s.make(U(6, 7))}); }));
    CHECK(yields(F(3), [](Shader& s) { return s.op_id(OpCompositeExtract, s.t_float(), {s.make(F(1, 2, 3)), 2}); }));
    CHECK(yields(F(1, 9, 3), [](Shader& s) { return s.op_id(OpCompositeInsert, s.t_vec(s.t_float(), 3), {s.f32(9), s.make(F(1, 2, 3)), 1}); }));
    CHECK(yields(F(1, 2), [](Shader& s) { return s.op_id(OpCopyObject, s.t_vec(s.t_float(), 2), {s.make(F(1, 2))}); }));
    CHECK(yields(F(0, 0), [](Shader& s) { return s.op_id(OpUndef, s.t_vec(s.t_float(), 2), {}); }));
    CHECK(yields(I(0, 0, 0), [](Shader& s) { return s.null_of(s.t_vec(s.t_int(), 3)); }));
    GIVES(OpVectorExtractDynamic, F(7), F(5, 6, 7), I(2));
    GIVES(OpVectorInsertDynamic, I(5, -1, 7), I(5, 6, 7), I(-1), U(1));
}

TEST_CASE(arrays_and_structs) {
    // struct { float a; uint b[3]; vec2 c; }, made whole, changed inside, read again.
    CHECK(yields(U(10, 99, 12), [](Shader& s) {
        const Id t = s.t_float(), u = s.t_uint(), three = s.t_array(u, 3), v2 = s.t_vec(t, 2), all = s.type(OpTypeStruct, {t, three, v2});
        const Id array = s.op_id(OpCompositeConstruct, three, {s.u32(10), s.u32(11), s.u32(12)});
        const Id made = s.op_id(OpCompositeConstruct, all, {s.f32(1), array, s.make(F(2, 3))});
        const Id changed = s.op_id(OpCompositeInsert, all, {s.u32(99), made, 1, 1});
        Words parts;
        for (uint32_t i = 0; i < 3; ++i) parts.push_back(s.op_id(OpCompositeExtract, u, {changed, 1, i}));
        return s.op_id(OpCompositeConstruct, s.t_vec(u, 3), parts);
    }));
    CHECK(yields(F(3, 4), [](Shader& s) {                                      // a constant of the same kind
        const Id v2 = s.t_vec(s.t_float(), 2), pair = s.t_array(v2, 2);
        return s.op_id(OpCompositeExtract, v2, {s.constant(OpConstantComposite, pair, {s.make(F(1, 2)), s.make(F(3, 4))}), 1});
    }));
}

TEST_CASE(matrices) {
    const std::vector<float> a = {1, 2, 3, 4, 5, 6}, b = {1, 2, 3, 4};          // two columns of three rows; two of two
    CHECK(yields(F(410, 520, 630), [&](Shader& s) { return s.op_id(OpMatrixTimesVector, s.t_vec(s.t_float(), 3), {matrix(s, 3, a), s.make(F(10, 100))}); }));
    CHECK(yields(F(321, 654), [&](Shader& s) { return s.op_id(OpVectorTimesMatrix, s.t_vec(s.t_float(), 2), {s.make(F(1, 10, 100)), matrix(s, 3, a)}); }));
    const auto column = [](const Value& wanted, uint32_t which, auto make) {
        return yields(wanted, [&](Shader& s) { return s.op_id(OpCompositeExtract, s.type_of(wanted), {make(s), which}); });
    };
    const auto mat = [](Shader& s, uint32_t rows, uint32_t columns) { return s.t_mat(s.t_vec(s.t_float(), rows), columns); };
    const auto product = [&](Shader& s) { return s.op_id(OpMatrixTimesMatrix, mat(s, 3, 2), {matrix(s, 3, a), matrix(s, 2, b)}); };
    CHECK(column(F(9, 12, 15), 0, product));
    CHECK(column(F(19, 26, 33), 1, product));
    const auto turned = [&](Shader& s) { return s.op_id(OpTranspose, mat(s, 2, 3), {matrix(s, 3, a)}); };
    CHECK(column(F(1, 4), 0, turned));
    CHECK(column(F(3, 6), 2, turned));
    CHECK(column(F(2, 2.5, 3), 1, [&](Shader& s) { return s.op_id(OpMatrixTimesScalar, mat(s, 3, 2), {matrix(s, 3, a), s.f32(0.5f)}); }));
    CHECK(column(F(100, 200, 300), 1, [&](Shader& s) { return s.op_id(OpOuterProduct, mat(s, 3, 2), {s.make(F(1, 2, 3)), s.make(F(10, 100))}); }));
    // One number of it, and one changed.
    CHECK(yields(F(6), [&](Shader& s) { return s.op_id(OpCompositeExtract, s.t_float(), {matrix(s, 3, a), 1, 2}); }));
    CHECK(column(F(4, 5, 0), 1, [&](Shader& s) { return s.op_id(OpCompositeInsert, mat(s, 3, 2), {s.f32(0), matrix(s, 3, a), 1, 2}); }));
}

TEST_CASE(determinant_and_inverse) {
    const std::vector<float> two = {1, 3, 2, 4}, three = {2, 0, 0, 0, 0, 4, 0, 1, 0}, four = {0, 0, 0, 1, 0, 0, 2, 0, 0, 4, 0, 0, 8, 0, 0, 0}, flat = {1, 2, 2, 4};
    const auto determinant = [](float wanted, uint32_t size, const std::vector<float>& m) {
        return yields(F(wanted), [&](Shader& s) { return s.ext(GDeterminant, s.t_float(), {matrix(s, size, m)}); }, "Determinant");
    };
    CHECK(determinant(-2, 2, two));
    CHECK(determinant(-8, 3, three));
    CHECK(determinant(64, 4, four));
    CHECK(determinant(0, 2, flat));
    const auto inverse = [](const Value& wanted, uint32_t column, uint32_t size, const std::vector<float>& m, std::vector<std::string>* undefined = nullptr) {
        return yields(wanted, [&](Shader& s) {
            const Id v = s.t_vec(s.t_float(), size);
            return s.op_id(OpCompositeExtract, v, {s.ext(GMatrixInverse, s.t_mat(v, size), {matrix(s, size, m)}), column});
        }, "MatrixInverse", 1, undefined);
    };
    CHECK(inverse(F(-2, 1.5), 0, 2, two));
    CHECK(inverse(F(1, -0.5), 1, 2, two));
    CHECK(inverse(F(0, 0.5, 0, 0), 2, 4, four));                               // row 2 of column 1 is 2
    CHECK(inverse(F(1, 0, 0, 0), 3, 4, four));
    std::vector<std::string> undefined;
    CHECK(inverse(F(0, 0), 0, 2, flat, &undefined));
    CHECK(undefined.size() == 1 && has(undefined[0], "no inverse"));
}

TEST_MAIN_BEGIN
RUN(swizzles);
RUN(parts);
RUN(arrays_and_structs);
RUN(matrices);
RUN(determinant_and_inverse);
TEST_MAIN_END
