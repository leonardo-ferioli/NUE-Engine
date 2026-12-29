// The order of a translation.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

using d3d11x::dxbc::ShaderKind;

Translator::Translator(const ShaderKey& key, const d3d11x::TranslateOptions& options, Translated& out) : key_(key), options_(options), out_(out) {}

void Translator::run() {
    std::string error;
    if (!decode(key_.code, program_, &error)) stop("%s", error.c_str());
    scan(program_, uses_);
    if (is_geometry()) {
        if (!decode(key_.rings.copy, copy_, &error)) stop("the program that copies vertices: %s", error.c_str());
        scan(copy_, uses_);
    }
    make_registers();
    running_ = &program_;
    out_.shader.kind = is_pixel() ? ShaderKind::Pixel : is_geometry() ? ShaderKind::Geometry : is_stream() ? ShaderKind::Compute : ShaderKind::Vertex;
    switch (key_.stage) {
        case Stage::Vertex:
            if (feeds_geometry()) {
                ring_out_.resize((key_.rings.vertex_item + 3) / 4);
                for (auto& vec4 : ring_out_) for (Cell& cell : vec4) cell = c_.cell(c_.t_u, c_.u(0));
            }
            vertex_begin();
            break;
        case Stage::Pixel: pixel_begin(); break;
        case Stage::Geometry: geometry_begin(); break;
        case Stage::Compute: stream_begin(); break;
        default: stop("the console has no programs for stage %u", uint32_t(key_.stage));
    }
    run_range(0, program_.cf.size());
    leave_guard();
    uint32_t model = kVertex;
    if (is_pixel()) { pixel_end(); model = kFragment; }
    else if (is_geometry()) { c_.end_program(); model = kGeometry; }
    else if (is_stream()) { c_.end_program(); model = kCompute; }
    else if (feeds_geometry()) vertex_ring_end();
    else vertex_end();
    finish_bindings();
    out_.shader.spirv = c_.m.finish(model);
}

}  // namespace nue::legacy::wiiu::latte::translation

namespace nue::legacy::wiiu::latte {

Translated translate(const ShaderKey& key, const d3d11x::TranslateOptions& options) {
    Translated out;
    try {
        translation::Translator(key, options, out).run();
    } catch (const translation::Unsupported& u) {
        out = {};
        out.error = u.what.empty() ? "the program is not translated" : u.what;
    }
    return out;
}
Translated translate(const ShaderKey& key) { return translate(key, d3d11x::TranslateOptions{}); }

}  // namespace nue::legacy::wiiu::latte
