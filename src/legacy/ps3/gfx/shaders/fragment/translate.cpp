// The driver: the program's instructions and constants, its functions, then main().
#include "shaders/fragment/translator.hpp"

namespace nue::legacy::ps3::rsx {
namespace shaders::fragment {
using namespace spirv;

void Translator::run() {
    shader_.kind = d3d11x::dxbc::ShaderKind::Pixel;
    w_.capability(CapShader);
    w_.execution_mode({7});                                               // OriginUpperLeft

    const auto read = [&](uint32_t slot, Words& to) {
        if ((size_t(slot) + 1) * 4 > key_.program.size()) return false;
        for (uint32_t i = 0; i < 4; ++i) to[i] = key_.program[size_t(slot) * 4 + i];
        return true;
    };
    std::string error;
    if (!walk(read, program_, error)) fail(error);
    for (uint32_t i = 0; i < program_.size(); ++i) {
        const Instruction& in = program_[i];
        by_slot_[in.slot] = i;
        if (in.constant_slot == kNone) continue;
        const auto number = uint32_t(constants_.size());
        if (number >= source_.constant_offsets.size() || source_.constant_offsets[number] != in.constant_slot * 16) fail("the places of the constants are those of another program");
        constants_[in.constant_slot] = number;
    }
    const auto count = uint32_t(constants_.size());
    const Member window{0, 0, false}, fog{16, 0, false}, units{32, 16, true}, constants{uint32_t(sizeof(FragmentUniforms)), count, false};
    if (count) resources_.uniforms({window, fog, units, constants}, uint32_t(sizeof(FragmentUniforms)) + count * 16);
    else resources_.uniforms({window, fog, units}, uint32_t(sizeof(FragmentUniforms)));

    registers_.plan(program_);
    const bool full = key_.control & 0x40;
    for (uint32_t i = 0; i < 4; ++i) if (i == 0 || (key_.targets >> i & 1)) registers_.uses((i ? i + 1 : 0) * (full ? 1 : 2), !full);        // r0, r2, r3, r4 or h0, h4, h6, h8
    if (key_.control & 0xE) registers_.uses(1, false);
    std::set<uint32_t> open;
    check_calls(0, open);

    const Id entry = w_.new_id();
    functions_[0] = entry;
    routine(0, entry);
    while (!to_write_.empty()) {
        const uint32_t slot = to_write_.back();
        to_write_.pop_back();
        routine(slot, functions_.at(slot));
    }

    w_.begin_main();
    w_.call(entry);
    hand_out();
    w_.op(OpReturn, {});
    resources_.number_them();
    shader_.spirv = w_.finish(kFragment);
}

}  // namespace shaders::fragment

Translated translate_fragment(const FragmentKey& key, const FragmentSource& source) {
    Translated t;
    shaders::fragment::Translator translator(key, source, t.shader);
    try {
        translator.run();
    } catch (const shaders::Unsupported& e) {
        t.shader = {};
        t.error = "fragment program: " + e.what;
    }
    return t;
}

}  // namespace nue::legacy::ps3::rsx
