// The driver: what the program needs, its functions, then main().
#include "shaders/vertex/translator.hpp"

namespace nue::legacy::ps3::rsx {
namespace shaders::vertex {
using namespace spirv;

void Translator::run() {
    shader_.kind = d3d11x::dxbc::ShaderKind::Vertex;
    w_.capability(CapShader);
    resources_.uniforms({{0, 468, false}, {7488, 16, false}, {7744, 0, false}, {7760, 0, false}, {7776, 2, false}, {7808, 2, false}, {7840, 4, false}, {7904, 0, true}}, sizeof(VertexUniforms));

    program_.first = key_.first;
    program_.start = key_.start;
    for (const Words& words : key_.program) program_.code.push_back(decode(words));
    bool chooses = false;
    for (const Instruction& in : program_.code) chooses |= in.input_indexed;
    if (chooses) attribute_array_ = w_.register_of(w_.t_array(w_.floats(), 16));

    Plan plan_;
    std::string error;
    if (!plan(program_, plan_, error)) fail(error);
    const Id entry = w_.new_id();
    if (plan_.structured) {
        for (const Routine& r : plan_.routines) functions_[r.entry] = r.entry == program_.start ? entry : w_.new_id();
        for (const Routine& r : plan_.routines) routine(r.body, functions_.at(r.entry));
    } else dispatcher(plan_.stretches, entry);

    w_.begin_main();
    fetch_attributes();
    w_.call(entry);
    hand_on();
    w_.op(OpReturn, {});
    resources_.number_them();
    shader_.spirv = w_.finish(kVertex);
}

}  // namespace shaders::vertex

Translated translate_vertex(const VertexKey& key) {
    Translated t;
    shaders::vertex::Translator translator(key, t.shader);
    try {
        translator.run();
    } catch (const shaders::Unsupported& e) {
        t.shader = {};
        t.error = "vertex program: " + e.what;
    }
    return t;
}

}  // namespace nue::legacy::ps3::rsx
