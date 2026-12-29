// Settings of the console that a shader cannot carry out. The log says so once for each; the picture goes on without them.
#pragma once
#include <cstdint>

namespace nue::legacy::dol::gx::shaders {

enum class Note : uint32_t { ZFreeze, CylindricWrap, SourceRow, DiffuseFunction, IndirectKind, LookupMissing, FogType, DepthOperation, PixelFormat };
void note(Note what, uint32_t value);           // value: the register

}  // namespace nue::legacy::dol::gx::shaders
