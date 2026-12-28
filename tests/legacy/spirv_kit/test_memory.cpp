// Buffers in their layouts, variables, and the atomic operations.
#include "kit.hpp"

#include <cstring>

using namespace kit;

static std::vector<std::byte> bytes_of(const Words& w) {
    std::vector<std::byte> b(w.size() * 4);
    std::memcpy(b.data(), w.data(), b.size());
    return b;
}
static uint32_t word_of(const std::vector<std::byte>& b, size_t i) {
    uint32_t w = 0;
    if (4 * i + 4 <= b.size()) std::memcpy(&w, b.data() + 4 * i, 4);
    return w;
}
// A buffer whose words count up, as floats: what a shader reads says where it read.
static std::vector<std::byte> counting(uint32_t count) {
    Words w;
    for (uint32_t i = 0; i < count; ++i) w.push_back(bits(float(i)));
    return bytes_of(w);
}

// layout(std140) uniform { vec4 a; float b[3]; mat2x3 c; layout(row_major) mat2x3 d; struct { float x; vec3 y; } e[2]; };
struct Uniforms {
    Shader s;
    Id f = s.t_float(), v2 = s.t_vec(f, 2), v3 = s.t_vec(f, 3), v4 = s.t_vec(f, 4), m = s.t_mat(v3, 2);
    Id floats = s.own_type(OpTypeArray, {f, s.u32(3)}), part = s.own_type(OpTypeStruct, {f, v3}), parts = s.own_type(OpTypeArray, {part, s.u32(2)});
    Id block = s.own_type(OpTypeStruct, {v4, floats, m, m, parts}), buffer = s.buffer(Uniform, block, 3);
    Uniforms() {
        s.decorate(block, {DecBlock});
        s.decorate(floats, {DecArrayStride, 16});
        s.decorate(parts, {DecArrayStride, 32});
        const uint32_t offsets[] = {0, 16, 64, 96, 144};
        for (uint32_t i = 0; i < 5; ++i) s.decorate_member(block, i, {DecOffset, offsets[i]});
        for (const uint32_t i : {2u, 3u}) s.decorate_member(block, i, {DecMatrixStride, 16});
        s.decorate_member(block, 2, {DecColMajor});
        s.decorate_member(block, 3, {DecRowMajor});
        s.decorate_member(part, 0, {DecOffset, 0});
        s.decorate_member(part, 1, {DecOffset, 16});
    }
    Id read(Id type, const Words& indices) {
        Words constants;
        for (const uint32_t i : indices) constants.push_back(s.u32(i));
        return s.load(type, s.at(Uniform, type, buffer, constants));
    }
};

TEST_CASE(uniform_buffers) {
    struct Case { Value wanted; Words indices; };
    const Case cases[] = {
        {F(0, 1, 2, 3), {0}}, {F(2), {0, 2}}, {F(4), {1, 0}}, {F(12), {1, 2}},
        {F(16, 17, 18), {2, 0}}, {F(20, 21, 22), {2, 1}}, {F(22), {2, 1, 2}},            // columns, 16 bytes apart
        {F(24, 28, 32), {3, 0}}, {F(25, 29, 33), {3, 1}}, {F(33), {3, 1, 2}},            // rows, 16 bytes apart
        {F(36), {4, 0, 0}}, {F(40, 41, 42), {4, 0, 1}}, {F(48, 49, 50), {4, 1, 1}}, {F(50), {4, 1, 1, 2}},
    };
    for (const Case& c : cases) {
        Uniforms u;
        u.s.give(0, u.read(u.s.type_of(c.wanted), c.indices), c.wanted);
        Invocation io;
        io.buffers[3] = counting(52);
        CHECK(run(u.s.done(), io) && same(c.wanted, io.outputs[0], "member " + std::to_string(c.indices[0])));
    }
}

// The whole struct in one load, and indices that the shader works out.
TEST_CASE(uniform_buffers_as_a_whole) {
    Uniforms u;
    Shader& s = u.s;
    const Id all = s.load(u.block, u.buffer), i = s.input(0, s.t_int(), true);
    s.give(0, s.op_id(OpCompositeExtract, u.f, {all, 1, 2}), F(0));
    s.give(1, s.op_id(OpCompositeExtract, u.v3, {all, 3, 1}), F(0, 0, 0));
    s.give(2, s.op_id(OpCompositeExtract, u.v3, {all, 4, 1, 1}), F(0, 0, 0));
    s.give(3, s.load(u.f, s.at(Uniform, u.f, u.buffer, {s.u32(1), i})), F(0));
    s.give(4, s.load(u.v3, s.at(Uniform, u.v3, u.buffer, {s.u32(4), i, s.u32(1)})), F(0, 0, 0));
    s.give(5, s.op_id(OpMatrixTimesVector, u.v3, {u.read(u.m, {3}), s.make(F(1, 2))}), F(0, 0, 0));
    const Id column = s.at(Uniform, u.v3, u.buffer, {s.u32(3), i});            // a pointer to a column that lies in rows, and on from there
    s.give(6, s.load(u.f, s.at(Uniform, u.f, column, {s.i32(2)})), F(0));
    Invocation io;
    io.buffers[3] = counting(52);
    io.inputs[0] = words(1);
    CHECK(run(s.done(), io));
    CHECK(same(F(12), io.outputs[0], "b[2]"));
    CHECK(same(F(25, 29, 33), io.outputs[1], "d[1]"));
    CHECK(same(F(48, 49, 50), io.outputs[2], "e[1].y"));
    CHECK(same(F(8), io.outputs[3], "b[i]"));
    CHECK(same(F(48, 49, 50), io.outputs[4], "e[i].y"));
    CHECK(same(F(74, 86, 98), io.outputs[5], "d * (1, 2)"));
    CHECK(same(F(33), io.outputs[6], "d[i].z"));
}

// buffer { uint count; uint numbers[3]; vec2 more[]; }, of the two kinds that there are for one.
struct Storage430 {
    Shader s{kCompute};
    uint32_t storage;
    Id u = s.t_uint(), f = s.t_float(), v2 = s.t_vec(f, 2);
    Id numbers = s.own_type(OpTypeArray, {u, s.u32(3)}), more = s.own_type(OpTypeRuntimeArray, {v2}), block = s.own_type(OpTypeStruct, {u, numbers, more}), buffer;
    explicit Storage430(uint32_t storage_class) : storage(storage_class), buffer(s.buffer(storage_class, block, 1)) {
        if (storage == StorageBuffer) s.extension("SPV_KHR_storage_buffer_storage_class");
        s.decorate(block, {storage == StorageBuffer ? DecBlock : DecBufferBlock});
        s.decorate(numbers, {DecArrayStride, 4});
        s.decorate(more, {DecArrayStride, 8});
        for (uint32_t i = 0; i < 3; ++i) s.decorate_member(block, i, {DecOffset, i * i * 4});
    }
    Id at(Id type, const Words& indices) {
        Words constants;
        for (const uint32_t i : indices) constants.push_back(s.u32(i));
        return s.at(storage, type, buffer, constants);
    }
};

TEST_CASE(storage_buffers) {
    for (const uint32_t storage : {uint32_t(Uniform), uint32_t(StorageBuffer)}) {
        Storage430 b(storage);
        Shader& s = b.s;
        const Id length = s.op_id(OpArrayLength, b.u, {b.buffer, 2});
        s.op(OpStore, {b.at(b.u, {0}), length});
        const Id one = b.at(b.u, {1, 1});
        s.op(OpStore, {one, s.op_id(OpIAdd, b.u, {s.load(b.u, one), s.u32(100)})});
        s.op(OpCopyMemory, {b.at(b.v2, {2, 0}), b.at(b.v2, {2, 1})});
        s.op(OpStore, {b.at(b.f, {2, 1, 1}), s.f32(0.5f)});
        s.op(OpControlBarrier, {s.u32(2), s.u32(2), s.u32(264)});
        s.op(OpMemoryBarrier, {s.u32(1), s.u32(72)});
        Invocation io;
        io.buffers[1] = bytes_of({7, 1, 2, 3, 0, 0, bits(8), bits(9), 5});      // 36 bytes: two elements and a half
        CHECK(run(s.done(), io));
        const Words wanted = {2, 1, 102, 3, bits(8), bits(9), bits(8), bits(0.5f), 5};
        CHECK(io.buffers[1] == bytes_of(wanted));
        CHECK_EQ(word_of(io.buffers[1], 0), 2u);
    }
}

TEST_CASE(outside_of_a_buffer) {
    Storage430 b(Uniform);
    Shader& s = b.s;
    const Id i = s.load(b.u, b.at(b.u, {0}));
    const Id there = s.at(Uniform, b.f, b.buffer, {s.u32(2), i, s.u32(0)});
    s.op(OpStore, {b.at(b.u, {1, 0}), s.op_id(OpBitcast, b.u, {s.load(b.f, there)})});
    s.op(OpStore, {there, s.f32(1)});
    const Words module = s.done();
    Invocation io;
    CHECK(has(failure(module, io), "OpLoad: the buffer of binding 1 was not given"));
    io.buffers[1] = bytes_of({2, 9, 9, 9, 1, 1, 1, 1});
    CHECK(has(failure(module, io), "OpLoad: reads byte 32 of the buffer of binding 1, which has 32"));
    io.buffers[1] = bytes_of({0xffffffffu, 9, 9, 9, 1, 1, 1, 1});               // a place that no offset can name
    CHECK(has(failure(module, io), "OpLoad: reads byte"));
    io.robust = true;
    CHECK(run(module, io));
    CHECK(io.buffers[1] == bytes_of({0xffffffffu, 0, 9, 9, 1, 1, 1, 1}));
    io.buffers.clear();
    CHECK(run(module, io) && io.buffers.empty());
}

TEST_CASE(variables) {
    // A private array with initial values, changed at an index of the shader's choice; a second run begins anew.
    Shader s;
    const Id f = s.t_float(), four = s.t_array(f, 4), i = s.input(0, s.t_int(), true);
    const Id numbers = s.global(Private, four, s.constant(OpConstantComposite, four, {s.f32(1), s.f32(2), s.f32(3), s.f32(4)}));
    const Id copy = s.local(four), place = s.at(Private, f, numbers, {i});
    s.op(OpStore, {place, s.op_id(OpFAdd, f, {s.load(f, place), s.f32(10)})});
    s.op(OpStore, {copy, s.load(four, numbers)});
    Words sum;
    for (uint32_t n = 0; n < 4; ++n) sum.push_back(s.load(f, s.at(Function, f, copy, {s.u32(n)})));
    s.give(0, s.op_id(OpCompositeConstruct, s.t_vec(f, 4), sum), F(0, 0, 0, 0));
    const Words module = s.done();
    for (int turn = 0; turn < 2; ++turn) {
        Invocation io;
        io.inputs[0] = words(2);
        CHECK(run(module, io) && same(F(1, 2, 13, 4), io.outputs[0], "the array"));
    }
    Invocation io;
    io.inputs[0] = words(4);
    CHECK(has(failure(module, io), "index 4 into a array of 4 times float"));
    io.inputs[0] = words(-1);
    CHECK(has(failure(module, io), "index -1 into"));
}

TEST_CASE(atomics) {
    struct Case { uint32_t op, before, operand, after; };
    const Case cases[] = {
        {OpAtomicLoad, 5, 0, 5}, {OpAtomicExchange, 5, 9, 9}, {OpAtomicIIncrement, 0xffffffffu, 0, 0}, {OpAtomicIDecrement, 0, 0, 0xffffffffu}, {OpAtomicIAdd, 5, 9, 14},
        {OpAtomicISub, 5, 9, uint32_t(-4)}, {OpAtomicSMin, 5, uint32_t(-1), uint32_t(-1)}, {OpAtomicUMin, 5, uint32_t(-1), 5}, {OpAtomicSMax, 5, uint32_t(-1), 5},
        {OpAtomicUMax, 5, uint32_t(-1), uint32_t(-1)}, {OpAtomicAnd, 6, 3, 2}, {OpAtomicOr, 6, 3, 7}, {OpAtomicXor, 6, 3, 5},
    };
    for (const Case& c : cases) {
        Storage430 b(Uniform);
        Shader& s = b.s;
        const Id shared = s.global(Workgroup, b.u), place = b.at(b.u, {1, 0});
        const bool alone = c.op == OpAtomicLoad || c.op == OpAtomicIIncrement || c.op == OpAtomicIDecrement;
        const auto run_it = [&](Id pointer) {
            Words w{pointer, s.u32(1), s.u32(0)};
            if (!alone) w.push_back(s.u32(c.operand));
            return s.op_id(c.op, b.u, w);
        };
        s.op(OpStore, {b.at(b.u, {0}), run_it(place)});                         // what was there
        s.op(OpAtomicStore, {shared, s.u32(1), s.u32(0), s.u32(c.before)});     // the same in shared memory
        s.op(OpStore, {b.at(b.u, {1, 1}), run_it(shared)});
        s.op(OpStore, {b.at(b.u, {1, 2}), s.op_id(OpAtomicLoad, b.u, {shared, s.u32(1), s.u32(0)})});
        Invocation io;
        io.buffers[1] = bytes_of({0, c.before, 0, 0});
        CHECK(run(s.done(), io));
        const std::string name = isa::op_name(c.op);
        CHECK(same(U(c.before, c.after, c.before, c.after), {word_of(io.buffers[1], 0), word_of(io.buffers[1], 1), word_of(io.buffers[1], 2), word_of(io.buffers[1], 3)}, name));
    }
    // Exchange if it is still what one thinks.
    for (const uint32_t expected : {5u, 6u}) {
        Storage430 b(Uniform);
        Shader& s = b.s;
        s.op(OpStore, {b.at(b.u, {0}), s.op_id(OpAtomicCompareExchange, b.u, {b.at(b.u, {1, 0}), s.u32(1), s.u32(0), s.u32(0), s.u32(9), s.u32(expected)})});
        Invocation io;
        io.buffers[1] = bytes_of({0, 5});
        CHECK(run(s.done(), io));
        CHECK_EQ(word_of(io.buffers[1], 0), 5u);
        CHECK_EQ(word_of(io.buffers[1], 1), expected == 5 ? 9u : 5u);
    }
}

TEST_MAIN_BEGIN
RUN(uniform_buffers);
RUN(uniform_buffers_as_a_whole);
RUN(storage_buffers);
RUN(outside_of_a_buffer);
RUN(variables);
RUN(atomics);
TEST_MAIN_END
