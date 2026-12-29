// Microcode that is broken: cut off, with a wrong bit, or no microcode at all. The translator says what is wrong, or gives a module that is a module; it never falls over.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;

namespace {
Program everything() {
    Program p;
    p.alu({{op(op2::MOVA_INT, none(0), r(0, 0)), mov(y(1), kc0(3, 1))}, {mov(x(1), relative(r(2, 0))), op(op2::PRED_SETGT, none(1), r(0, 1), lit(0.5f)).execute().predicates()}}, PUSH_BEFORE, {1, 0, 1});
    Tex t;
    t.op = 16; t.resource = 1; t.target = 2;
    p.tex({t});
    p.flow(ELSE, p.here() + 1, 0);
    p.flow(POP, p.here() + 1, 1);
    p.flow(LOOP_START, 9, 0, ACTIVE, 1);
    p.alu({{op(op2::ADD, x(1), r(1, 0), relative(c(4, 0))).indexed(4), op(op2::SETGT, w(1), r(1, 0), one())}});
    p.alu({{op(op2::PRED_SETNE, none(0), r(1, 3), zero()).execute()}}, BREAK_CLAUSE);
    p.flow(CALL, 0);
    p.flow(LOOP_END, 5);
    p.export_pixel(0, 1).end();
    p.target(7, p.here());
    p.alu({reduction(op2::DOT4, 3, 15, {r(1, 0), r(1, 1), r(1, 2), one()}, {r(2, 0), r(2, 1), r(2, 2), r(2, 3)})});
    p.flow(RETURN);
    return p;
}
uint32_t translated = 0, stopped = 0;

// Either a reason, or a module that the evaluator takes.
void must_be_sane(const ShaderKey& key) {
    const latte::Translated t = latte::translate(key);
    if (!t.error.empty()) {
        ++stopped;
        CHECK(t.shader.spirv.empty());
        return;
    }
    ++translated;
    spirv::Evaluator e;
    std::string error;
    const bool good = e.load(t.shader.spirv, &error);
    CHECK(good);
    if (!good) std::printf("  %s\n%s", error.c_str(), latte::disassemble(key.code).c_str());
    ShaderKey trimmed = key;
    latte::trim(trimmed);
    CHECK(latte::translate(trimmed).error.empty());
}
}  // namespace

TEST_CASE(the_whole_program) {
    Machine m(pixel_key(everything()));
    CHECK(m.ready);
    m.layer.loops[1] = 3 | 1u << 24;
    m.call.inputs[0] = {0, bits(1), 0, 0};
    m.run();
}

TEST_CASE(cut_off) {
    const std::vector<uint32_t> words = everything().words();
    for (size_t size = 0; size < words.size(); ++size) {
        ShaderKey k = pixel_key(everything());
        k.code.resize(size);
        const latte::Translated t = latte::translate(k);
        CHECK(!t.error.empty());
        CHECK(t.shader.spirv.empty());
        latte::disassemble(k.code);
        latte::trim(k);
    }
}

TEST_CASE(a_wrong_bit) {
    translated = stopped = 0;
    const ShaderKey whole = pixel_key(everything());
    for (size_t word = 0; word < whole.code.size(); ++word) {
        for (uint32_t bit = 0; bit < 32; ++bit) {
            ShaderKey k = whole;
            k.code[word] ^= 1u << bit;
            must_be_sane(k);
            latte::disassemble(k.code);
        }
    }
    CHECK(translated > 200);
    CHECK(stopped > 200);
}

TEST_CASE(a_vertex_program_with_a_wrong_bit) {
    translated = stopped = 0;
    Program p;
    Vtx v;
    v.buffer = 130; v.target = 3;
    p.flow(CALL_FS).vtx({v}).alu({{op3i(op3::MULADD, x(2), r(1, 0), r(3, 0), pv(1)), op(op2::EXP_IEEE, y(2), r(1, 1))}}).memory(STREAM0, 0, 2).export_position(2).export_parameter(0, 3, 2);
    ShaderKey whole = vertex_key(p);
    const latte::AttribStream a{0, 0, 0, 0x13, 0, 0, 0x00010203, 3};
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader({&a, 1}), whole.fetch, nullptr));
    whole.semantics[0] = 0;
    for (const auto stage : {d3d11x::Stage::Vertex, d3d11x::Stage::Compute}) {
        whole.stage = stage;
        whole.stream.buffers = 1;
        whole.stream.strides[0] = 4;
        for (size_t word = 0; word < whole.code.size(); ++word) for (uint32_t bit = 0; bit < 32; ++bit) {
            ShaderKey k = whole;
            k.code[word] ^= 1u << bit;
            must_be_sane(k);
        }
    }
    CHECK(translated > 100);
    CHECK(stopped > 100);
}

TEST_CASE(noise) {
    // Words without a meaning, half of them with instructions that exist where control flow is.
    uint32_t state = 1;
    const auto next = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
    for (uint32_t round = 0; round < 3000; ++round) {
        ShaderKey k = pixel_key(everything());
        k.code.resize(4 + next() % 60);
        for (uint32_t& w : k.code) w = next();
        if (round & 1) for (size_t n = 0; n + 1 < k.code.size() && n < 12; n += 2) { k.code[n] = next() % 24; k.code[n + 1] = (next() % 48) << 23 | 1u << 31 | (n == 10 ? 1u << 21 : 0); }
        must_be_sane(k);
        latte::disassemble(k.code);
        std::vector<uint8_t> bytes;
        for (const uint32_t w : k.code) for (uint32_t n = 0; n < 4; ++n) bytes.push_back(uint8_t(w >> n * 8));
        std::vector<latte::Fetch> fetch;
        latte::read_fetch_shader(bytes, fetch, nullptr);
    }
}

TEST_CASE(strange_registers) {
    // Whatever the registers hold: a reason or a module.
    uint32_t state = 7;
    const auto next = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
    Program v;
    v.flow(CALL_FS).export_position(1, 60, 4).export_parameter(0, 1, 3);
    for (uint32_t round = 0; round < 2000; ++round) {
        ShaderKey k = pixel_key(everything());
        for (uint32_t& w : k.semantics) w = next();
        for (uint32_t& w : k.outputs) w = next();
        for (uint32_t& w : k.input_control) w = next();
        for (uint8_t& t : k.textures) t = uint8_t(next() % 24);
        for (uint8_t& t : k.targets) t = uint8_t(next() % 3);
        k.output_control = next(); k.export_control = next(); k.alpha_test = next(); k.interpolation = next(); k.color_control = next(); k.registers = next() % 128; k.primitive = next() % 8;
        must_be_sane(k);
        ShaderKey a = vertex_key(v);
        for (uint32_t& w : a.outputs) w = next();
        for (uint32_t& w : a.semantics) w = next() % 8;
        a.output_control = next(); a.clip_control = next(); a.primitive = next() % 3;
        for (uint32_t n = 0; n < 6; ++n) {
            latte::Fetch f;
            f.semantic = uint8_t(next() % 8); f.buffer = uint8_t(next() % 16); f.offset = next() % 64; f.format = uint8_t(next() % 64); f.number = uint8_t(next() % 3); f.endian = uint8_t(next() % 4);
            f.is_signed = next() & 1; f.per_instance = next() & 1; f.no_zero = next() & 1; f.step = uint8_t(next() % 4);
            for (uint8_t& s : f.select) s = uint8_t(next() % 8);
            a.fetch.push_back(f);
        }
        must_be_sane(a);
    }
}

TEST_MAIN_BEGIN
    RUN(the_whole_program);
    RUN(cut_off);
    RUN(a_wrong_bit);
    RUN(a_vertex_program_with_a_wrong_bit);
    RUN(noise);
    RUN(strange_registers);
TEST_MAIN_END
