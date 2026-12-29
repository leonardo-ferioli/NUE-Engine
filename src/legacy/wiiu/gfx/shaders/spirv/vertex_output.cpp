// The end of a vertex: position, size of a point, distances to clipping planes, parameters. The program exports up to three more vectors after the position; PA_CL_VS_OUT_CNTL says
// which of them there are and what is in them.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

namespace {
// PA_CL_VS_OUT_CNTL
constexpr uint32_t kPointSize = 1u << 16, kLayer = 1u << 18, kViewport = 1u << 19, kKillFlag = 1u << 20, kMisc = 1u << 21, kDistances0 = 1u << 22, kDistances1 = 1u << 23;
constexpr uint32_t kDirect3DClipSpace = 1u << 19;          // PA_CL_CLIP_CNTL
}

std::array<Cell, 4>* Translator::position_vector(uint32_t enabled_by) {
    const uint32_t control = key_.output_control;
    if (!(control & enabled_by)) return nullptr;
    uint32_t place = 1;
    for (const uint32_t before : {kMisc, kDistances0, kDistances1}) {
        if (before == enabled_by) break;
        place += (control & before) != 0;
    }
    const auto it = positions_.find(place);
    return it == positions_.end() ? nullptr : &it->second;
}

// A parameter is declared when the program exports it, and also when SPI_VS_OUT_ID names it: a pixel program that reads it must find it.
std::vector<uint32_t> Translator::declared_parameters() const {
    std::vector<uint32_t> v;
    std::set<uint32_t> seen;
    for (uint32_t p = 0; p < 32; ++p) {
        const uint32_t semantic = key_.outputs[p / 4] >> (p % 4 * 8) & 0xFF;
        const bool named = semantic != 0 && semantic != 0xFF && seen.insert(semantic).second;
        if (named || uses_.parameters.count(p)) v.push_back(p);
    }
    return v;
}

void Translator::prepare_vertex_outputs() {
    Module& m = c_.m;
    outputs_.position = builtin(Output, BiPosition, c_.vec(c_.t_f, 4));
    m.decorate(outputs_.position, {DecInvariant});         // a second pass over the same vertices has to meet the depth of the first
    if (is_points() && !is_geometry()) outputs_.point_size = builtin(Output, BiPointSize, c_.t_f);
    if (is_geometry() && key_.rings.output == 0) { outputs_.point_size = builtin(Output, BiPointSize, c_.t_f); m.capability(CapGeometryPointSize); }
    for (const uint32_t p : declared_parameters()) {
        const Id variable = m.global(Output, c_.vec(c_.t_f, 4));
        m.decorate(variable, {DecLocation, p});
        outputs_.parameters[p] = variable;
    }
}

void Translator::write_position() {
    Module& m = c_.m;
    const uint32_t control = key_.output_control;
    const auto it = positions_.find(0);
    if (it == positions_.end()) m.op(OpStore, {outputs_.position, m.null_of(c_.vec(c_.t_f, 4))});
    else {
        std::array<Cell, 4>& p = it->second;
        Module::Words parts;
        for (Cell& cell : p) parts.push_back(c_.as_f(c_.load(cell)));
        if (!(key_.clip_control & kDirect3DClipSpace)) parts[2] = c_.op_f(OpFMul, c_.op_f(OpFAdd, parts[2], parts[3]), c_.f(0.5f));      // -w to w becomes 0 to w
        m.op(OpStore, {outputs_.position, m.construct(c_.vec(c_.t_f, 4), parts)});
    }
    if (control & kKillFlag) stop("the program throws vertices away (VTX_KILL_FLAG)");
    std::array<Cell, 4>* misc = position_vector(kMisc);
    if (outputs_.point_size) {
        const Id size = misc && (control & kPointSize) ? c_.load((*misc)[0]) : layer(3);
        m.op(OpStore, {outputs_.point_size, c_.op_f(OpFDiv, c_.as_f(size), c_.as_f(layer(4)))});
    }
    if (misc && (control & (kLayer | kViewport)) && !is_geometry()) stop("a vertex program chooses the layer or the viewport of its triangle");
    const auto choose = [&](uint32_t bit, Id& variable, uint32_t which, uint32_t channel) {
        if (!misc || !(control & bit)) return;
        if (!variable) variable = builtin(Output, which, c_.t_i);
        m.op(OpStore, {variable, c_.as_i(c_.load((*misc)[channel]))});
    };
    choose(kLayer, outputs_.layer, BiLayer, 2);
    if (misc && (control & kViewport)) m.capability(CapMultiViewport);
    choose(kViewport, outputs_.viewport, BiViewportIndex, 3);
    write_distances(control & 0xFF, outputs_.clip, BiClipDistance);
    write_distances(control >> 8 & 0xFF, outputs_.cull, BiCullDistance);
}

// Eight distances in two vectors. Those that are enabled follow each other without gaps, as a graphics card wants them.
void Translator::write_distances(uint32_t enabled, Id& output, uint32_t builtin_number) {
    std::vector<Id> values;
    for (uint32_t n = 0; n < 8; ++n) {
        if (!(enabled >> n & 1)) continue;
        std::array<Cell, 4>* v = position_vector(n < 4 ? kDistances0 : kDistances1);
        if (v) values.push_back(c_.as_f(c_.load((*v)[n & 3])));
    }
    if (values.empty()) return;
    Module& m = c_.m;
    if (!output) {
        output = builtin(Output, builtin_number, m.t_array(c_.t_f, uint32_t(values.size())));
        m.capability(builtin_number == BiClipDistance ? CapClipDistance : CapCullDistance);
    }
    for (uint32_t n = 0; n < values.size(); ++n) m.op(OpStore, {m.pure(OpAccessChain, m.t_ptr(Output, c_.t_f), {output, c_.u(n)}), values[n]});
}

void Translator::write_parameters() {
    for (const auto& [p, variable] : outputs_.parameters) {
        const auto it = parameters_.find(p);
        c_.m.op(OpStore, {variable, it == parameters_.end() ? c_.m.null_of(c_.vec(c_.t_f, 4)) : vector_of(it->second)});
    }
}

void Translator::vertex_end() {
    prepare_vertex_outputs();
    write_position();
    write_parameters();
    c_.end_program();
}

}  // namespace nue::legacy::wiiu::latte::translation
