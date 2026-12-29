#include "shaders/note.hpp"

#include <atomic>
#include <nue/core.h>

namespace nue::legacy::dol::gx::shaders {

void note(Note what, uint32_t value) {
    static std::atomic<uint32_t> told{0};
    const uint32_t bit = 1u << uint32_t(what);
    if (told.load(std::memory_order_relaxed) & bit || told.fetch_or(bit) & bit) return;
    const char* text = "";
    switch (what) {
        case Note::ZFreeze: text = "the depth of the last triangle for all that follow (BP 0x00 bit 19) is not carried out: decals may flicker"; break;
        case Note::CylindricWrap: text = "coordinates that wrap round a cylinder (BP 0x30 bit 17) are not carried out"; break;
        case Note::SourceRow: text = "a texture coordinate is made from a source that does not exist (XF 0x1040): taken as 0, 0"; break;
        case Note::DiffuseFunction: text = "a channel of light has the diffuse function 3 (XF 0x100E), which does not exist: taken as 2"; break;
        case Note::IndirectKind: text = "an indirect stage has the matrix kind 3 (BP 0x10), which does not exist: the coordinate is not moved"; break;
        case Note::LookupMissing: text = "a TEV stage asks for an indirect stage that is not there (BP 0x10): the coordinate is not moved. The console gives noise"; break;
        case Note::FogType: text = "a kind of fog without a name (BP 0xF1, type 1 or 3): taken as linear"; break;
        case Note::DepthOperation: text = "an operation of Z textures without a name (BP 0xF5, 3): taken as 2, instead of the triangle's depth"; break;
        case Note::PixelFormat: text = "a frame buffer of 16-bit colour (BP 0x43, format 2): drawn with 8 bits a channel, finer than the console's"; break;
    }
    nue_log_write(NUE_LOG_WARN, "dol_gfx.shaders", nullptr, 0, "%s (%06X)", text, unsigned(value));
}

}  // namespace nue::legacy::dol::gx::shaders
