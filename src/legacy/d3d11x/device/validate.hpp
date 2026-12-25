// Checks and completes descriptions before the renderer sees them. Each function returns an empty string, or what is wrong.
#pragma once
#include "nue_legacy/d3d11x/dxbc.hpp"
#include "nue_legacy/d3d11x/types.hpp"

namespace nue::d3d11x {
std::string complete(ResourceDesc& d);                              // fills in the number of mips
std::string complete(ViewDesc& v, const ResourceDesc& r);           // resolves kAll and Format::Unknown
ViewDesc whole_view(const ResourceDesc& r, ViewKind kind);          // what a null description means
std::string match_layout(std::span<const InputElement> elements, const std::vector<dxbc::SignatureElement>& inputs, std::vector<Attribute>& out);
}
