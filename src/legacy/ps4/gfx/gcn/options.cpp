// gcn: small pieces that every part uses (nue_legacy/ps4/gfx/gcn.hpp).
#include "nue_legacy/ps4/gfx/gcn.hpp"

namespace nue::legacy::ps4::gcn {
namespace {
bool same(const Attribute& a, const Attribute& b) {
    return a.first_register == b.first_register && a.components == b.components && a.descriptor == b.descriptor && a.table_register == b.table_register && a.offset == b.offset
        && a.per_instance == b.per_instance && a.step_register == b.step_register && a.data_format == b.data_format && a.number_format == b.number_format;
}
}  // namespace

bool TranslateOptions::operator==(const TranslateOptions& o) const {
    if (attributes.size() != o.attributes.size()) return false;
    for (size_t i = 0; i < attributes.size(); ++i) if (!same(attributes[i], o.attributes[i])) return false;
    return stage == o.stage && resource2 == o.resource2 && resource1 == o.resource1 && position_format == o.position_format && vertex_output_control == o.vertex_output_control
        && input_enable == o.input_enable && input_address == o.input_address && input_control == o.input_control && input_count == o.input_count && color_format == o.color_format
        && depth_format == o.depth_format && shader_control == o.shader_control && target_swizzle == o.target_swizzle && group_size == o.group_size && buffer_formats == o.buffer_formats
        && limits.max_uniform_range == o.limits.max_uniform_range && limits.draw_parameters == o.limits.draw_parameters && limits.demote_discard == o.limits.demote_discard;
}

}  // namespace nue::legacy::ps4::gcn
