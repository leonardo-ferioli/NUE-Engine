// acphal.dll: how a title gets to the audio processor.
#include "acp/hal.hpp"
#include "acp/parts.hpp"

#include "nue_legacy/xone/library.hpp"

#include <iterator>

namespace nue::legacy::xone::audio {
namespace {
HResult AcpHalAllocateShapeContexts(acp::Allocation* a) { return a ? acp::allocate_contexts(*a) : E_Pointer; }
HResult AcpHalReleaseShapeContexts() { acp::release_contexts(); return S_Ok; }
HResult AcpHalCreate(void** out) { if (!out) return E_Pointer; *out = (new acp::Hal)->guest(); return S_Ok; }

const Export kExports[] = {
    NUE_XONE_EXPORT("acphal.dll", AcpHalAllocateShapeContexts),
    NUE_XONE_EXPORT("acphal.dll", AcpHalReleaseShapeContexts),
    NUE_XONE_EXPORT("acphal.dll", AcpHalCreate),
};
}  // namespace

void add_audio_processor() { add_library("acphal.dll", kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::audio
