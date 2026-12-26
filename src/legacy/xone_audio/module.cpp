// The module's start: every part adds what it has.
#include "nue_legacy/xone_audio/audio.hpp"
#include "acp/parts.hpp"
#include "media/media.hpp"
#include "output/output.hpp"
#include "wasapi/parts.hpp"

#include "nue_legacy/xone/library.hpp"

#include <cstring>

namespace nue::legacy::xone::audio {

static AudioConfig& config() { static auto* c = new AudioConfig; return *c; }
const AudioConfig& settings() { return config(); }
uint32_t mix_channels() {
    if (const uint32_t n = settings().channels) return n >= 8 ? 8 : n >= 6 ? 6 : 2;
    return settings().silent ? 2 : device_channels();
}
void* task_copy(const void* data, size_t bytes) {
    static const uint64_t allocate = (add_builtin_libraries(), resolve_import("combase.dll", "CoTaskMemAlloc", 0));
    void* p = call_guest<void*>(current(), allocate, uint64_t(bytes));
    if (p) std::memcpy(p, data, bytes);
    return p;
}

void add_audio(const AudioConfig& value) {
    config() = value;
    add_activation();
    add_devices();
    add_media_device();
    add_audio_memory();
    add_audio_processor();
    add_media_foundation();
}

}  // namespace nue::legacy::xone::audio
