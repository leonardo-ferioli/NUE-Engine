#include "nue_legacy/host_video/decoder.hpp"

#include "black/makers.hpp"
#include "nue/core.h"

#include <mutex>
#include <utility>

namespace nue::legacy::host_video {
namespace {
struct Place {
    std::mutex mutex;
    MakeDecoder make;
    bool told[3] = {};                                  // that films of a codec are black, once for each
};
Place& place() { static Place* p = new Place; return *p; }                      // stays: a film may end after whatever else is static

const char* name(Codec codec) {
    switch (codec) {
    case Codec::H264: return "H.264";
    case Codec::Mpeg2: return "MPEG-2";
    case Codec::DivX: return "DivX";
    }
    return "this codec";
}

void tell(Codec codec) {
    const uint32_t which = uint32_t(codec);
    if (which < 3) {
        std::lock_guard lock(place().mutex);
        if (std::exchange(place().told[which], true)) return;
    }
    NUE_LOGW("host_video", "there is no decoder for %s: films play as black pictures of their size at their times. A port plugs one in with "
             "nue::legacy::host_video::set_decoder() (include/nue_legacy/host_video/decoder.hpp; src/legacy/host_video/README.md shows how)", name(codec));
}
}  // namespace

void set_decoder(MakeDecoder make) {
    std::lock_guard lock(place().mutex);
    place().make = std::move(make);
}

std::unique_ptr<Decoder> make_decoder(Codec codec) {
    MakeDecoder make;
    {
        std::lock_guard lock(place().mutex);
        make = place().make;                            // called without the lock: it may open a device, and may come back here
    }
    if (make)
        if (std::unique_ptr<Decoder> decoder = make(codec)) return decoder;
    tell(codec);
    return black_decoder(codec);
}

std::unique_ptr<Decoder> black_decoder(Codec codec) { return codec == Codec::H264 ? black_h264() : black_mpeg(codec); }

}  // namespace nue::legacy::host_video
