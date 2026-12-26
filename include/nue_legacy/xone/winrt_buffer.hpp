// Windows.Storage.Streams.IBuffer: bytes with a capacity and a length. What the layer gives and what it reads of the title's.
#pragma once
#include "nue_legacy/xone/winrt.hpp"

#include <vector>

namespace nue::legacy::xone {

inline constexpr Guid kIidBuffer{0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}}, kIidBufferByteAccess{0x905A0FEF, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
void* make_buffer(const void* data, size_t size);                                               // its length is the whole; one reference, the caller's
HResult read_buffer(X64Context& c, void* buffer, std::vector<uint8_t>& out);                    // any IBuffer, by its IBufferByteAccess

}  // namespace nue::legacy::xone
