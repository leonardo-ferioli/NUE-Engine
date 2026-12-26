// mfplat.dll and mfreadwrite.dll: Media Foundation starts, and has nothing to play. The titles seen so far use it for music that comes from a service of the
// console's maker; the layer is offline, so a reader for an address is refused the way Windows refuses one that cannot be reached.
#include "media/media.hpp"

#include "nue_legacy/xone/com.hpp"
#include "nue_legacy/xone/library.hpp"

#include "kernel/api.hpp"
#include "nue/core.h"

#include <iterator>
#include <string_view>

namespace nue::legacy::xone::audio {
namespace {
bool exists(const char16_t* path) { uint32_t about[9]; return kernel::GetFileAttributesExW(path, 0, about) != 0; }

HResult MFStartup(uint32_t version, uint32_t) { return (version & 0xFFFF) && version >> 16 > 2 ? int32_t(0xC00D36E3) : S_Ok; }            // MF_E_BAD_STARTUP_VERSION
HResult MFShutdown() { return S_Ok; }
HResult MFCreateMediaType(void** out) { if (!out) return E_Pointer; *out = nullptr; NUE_LOGW("xone", "MFCreateMediaType is not there yet"); return E_NotImpl; }
HResult MFInitMediaTypeFromWaveFormatEx(void*, const void*, uint32_t) { return E_NotImpl; }
HResult MFCreateSourceReaderFromURL(const char16_t* address, void*, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    if (!address || !address[0]) return E_InvalidArg;
    const std::u16string_view a(address);
    if (a.starts_with(u"https://")) return int32_t(0x80072EE7);             // the name of the server has no address
    if (a.starts_with(u"http://")) return int32_t(0xC00D0035);              // NS_E_CANNOTCONNECT
    if (!exists(address)) return hresult_from_win32(2);
    NUE_LOGW("xone", "MFCreateSourceReaderFromURL: reading files is not there yet");
    return int32_t(0xC00D36C4);                                             // MF_E_UNSUPPORTED_BYTESTREAM_TYPE
}

const Export kPlatform[] = {
    NUE_XONE_EXPORT("mfplat.dll", MFStartup),
    NUE_XONE_EXPORT("mfplat.dll", MFShutdown),
    NUE_XONE_ACCEPTED("mfplat.dll", MFCreateMediaType, "refused: there is no reader to give it to"),
    NUE_XONE_ACCEPTED("mfplat.dll", MFInitMediaTypeFromWaveFormatEx, "refused, as MFCreateMediaType"),
};
const Export kReader[] = {NUE_XONE_ACCEPTED("mfreadwrite.dll", MFCreateSourceReaderFromURL, "refused: offline for addresses, and files are not read yet")};
}  // namespace

void add_media_foundation() { add_library("mfplat.dll", kPlatform, std::size(kPlatform)); add_library("mfreadwrite.dll", kReader, std::size(kReader)); }

}  // namespace nue::legacy::xone::audio
