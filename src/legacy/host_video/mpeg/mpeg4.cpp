// Video object layers of ISO/IEC 14496-2 (6.2.3), which is what DivX writes.
#include "nue_legacy/host_video/decoder.hpp"
#include "bits/bit_reader.hpp"
#include "bits/limits.hpp"
#include "bits/ratio.hpp"
#include "bits/start_codes.hpp"
#include "mpeg/codes.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::host_video {
namespace {
void read_aspect(BitReader& r, StreamInfo& info) {
    static constexpr uint8_t kShapes[6][2] = {{0, 0}, {1, 1}, {12, 11}, {10, 11}, {16, 11}, {40, 33}};
    const uint32_t shape = r.bits(4);
    if (shape == 15) {
        const uint32_t width = r.bits(8), height = r.bits(8);
        set_ratio(width, height, info.sample_width, info.sample_height);
    } else if (shape < 6) {
        info.sample_width = kShapes[shape][0];
        info.sample_height = kShapes[shape][1];
    }
}

bool read_layer(std::span<const uint8_t> body, StreamInfo& out) {
    BitReader r(body, Escapes::None);
    StreamInfo info;
    r.flag();                                           // random_accessible_vol
    info.profile = r.bits(8);                           // video_object_type_indication: 1 Simple, 17 Advanced Simple
    if (r.flag()) r.skip(4 + 3);                        // the version of the standard, a priority
    read_aspect(r, info);
    bool low_delay = false;                             // when it does not say so, there may be B pictures: DivX writes them under more than one profile
    if (r.flag()) {
        r.skip(2);                                      // chroma_format: 4:2:0 is the only one
        low_delay = r.flag();
        if (r.flag()) r.skip(79);                       // rate and buffer of the bit stream
    }
    const uint32_t shape = r.bits(2);                   // 0: a rectangle; the others are cut-outs without a size of their own, which no film is
    if (shape != 0) r.fail();
    if (!r.flag()) r.fail();
    const uint32_t ticks = r.bits(16);                  // in a second
    if (ticks == 0) r.fail();
    if (!r.flag()) r.fail();
    info.fixed_rate = r.flag();
    if (info.fixed_rate) {
        const uint32_t each = r.bits(std::max(uint32_t(std::bit_width(ticks - 1)), 1u));       // as many bits as the largest one below `ticks` needs
        set_ratio(ticks, each, info.rate_numerator, info.rate_denominator);
    }
    if (!r.flag()) r.fail();
    info.crop_width = r.bits(13);
    if (!r.flag()) r.fail();
    info.crop_height = r.bits(13);
    if (!r.flag()) r.fail();
    info.interlaced = r.flag();
    if (!r.ok() || info.crop_width == 0 || info.crop_height == 0) return false;
    info.width = (info.crop_width + 15) / 16 * 16;
    info.height = (info.crop_height + 15) / 16 * 16;
    if (info.width / 16 * (info.height / 16) > kMostMacroblocks) return false;
    info.reorder_frames = low_delay ? 0 : 1;
    info.reference_frames = low_delay ? 1 : 2;
    out = info;
    return true;
}
}  // namespace

bool read_mpeg4(std::span<const uint8_t> stream, StreamInfo& out) {
    StartCodes codes(stream);
    Section section;
    while (codes.next(section))
        if (section.code >= mpeg::FirstLayer && section.code <= mpeg::LastLayer) return read_layer(section.body, out);
    return false;
}

}  // namespace nue::legacy::host_video
