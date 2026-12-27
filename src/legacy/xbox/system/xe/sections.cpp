// Sections that are not loaded at the start: a title keeps the code and the data of a part of it in one and says when it needs them. The loader has the bytes and counts.
#include "xe/xe.hpp"

namespace nue::legacy::xbox::system::xe {
namespace {
NtStatus XeLoadSection(X86Context& ctx, uint32_t section) { return Kernel::of(ctx).bridge.image().load_section(section); }
NtStatus XeUnloadSection(X86Context& ctx, uint32_t section) { return Kernel::of(ctx).bridge.image().unload_section(section); }
}  // namespace

void add_sections(Exports& e) {
    NUE_XBOX_EXPORT(e, XeLoadSection);
    NUE_XBOX_EXPORT(e, XeUnloadSection);
}

}  // namespace nue::legacy::xbox::system::xe
