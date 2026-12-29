// Sequence headers of ISO/IEC 13818-2 (H.262) and 11172-2: MPEG-2 is MPEG-1 with extensions after its headers.
#include "nue_legacy/host_video/decoder.hpp"
#include "bits/bit_reader.hpp"
#include "bits/limits.hpp"
#include "bits/ratio.hpp"
#include "bits/start_codes.hpp"
#include "mpeg/codes.hpp"

namespace nue::legacy::host_video {
namespace {
constexpr uint32_t kRates[9][2] = {{0, 0}, {24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}};
constexpr uint32_t kShapes[5][2] = {{0, 0}, {1, 1}, {4, 3}, {16, 9}, {221, 100}};       // of the whole picture, but for the first two

struct Header {                                         // 6.2.2.1
    uint32_t width = 0, height = 0, aspect = 0, rate = 0;
};

bool read_header(std::span<const uint8_t> body, Header& h) {
    BitReader r(body, Escapes::None);
    h.width = r.bits(12);
    h.height = r.bits(12);
    h.aspect = r.bits(4);
    h.rate = r.bits(4);
    r.skip(18);                                         // bit_rate_value
    if (!r.flag()) r.fail();                            // a bit that is always 1
    r.skip(11);                                         // vbv_buffer_size_value, constrained_parameters_flag
    if (r.flag()) r.skip(64 * 8);                       // the two matrices of the quantiser
    if (r.flag()) r.skip(64 * 8);
    return r.ok() && h.aspect != 0 && h.rate != 0;      // 0 is forbidden for both
}

// 6.2.2.3. `body` begins with the number of the extension.
bool read_extension(std::span<const uint8_t> body, Header& h, StreamInfo& info) {
    BitReader r(body, Escapes::None);
    r.skip(4);
    info.profile = r.bits(4);                           // with the bit that announces profiles that do not contain each other
    info.level = r.bits(4);
    info.interlaced = !r.flag();                        // progressive_sequence
    if (r.bits(2) == 0) r.fail();                       // chroma_format: 0 is reserved
    h.width |= r.bits(2) << 12;
    h.height |= r.bits(2) << 12;
    r.skip(12);                                         // bit_rate_extension
    if (!r.flag()) r.fail();
    r.skip(8);                                          // vbv_buffer_size_extension
    const bool low_delay = r.flag();                    // there are no B pictures
    const uint32_t times = r.bits(2) + 1, over = r.bits(5) + 1;
    info.reorder_frames = low_delay ? 0 : 1;
    info.reference_frames = low_delay ? 1 : 2;
    if (h.rate < 9) set_ratio(uint64_t(kRates[h.rate][0]) * times, uint64_t(kRates[h.rate][1]) * over, info.rate_numerator, info.rate_denominator);
    return r.ok();
}

// 6.2.2.4: colours, and the size that the aspect ratio is about.
void read_display_extension(std::span<const uint8_t> body, StreamInfo& info, uint32_t& width, uint32_t& height) {
    BitReader r(body, Escapes::None);
    r.skip(4 + 3);                                      // its number, video_format
    StreamInfo with = info;
    if (r.flag()) {
        with.colour_primaries = r.bits(8);
        with.transfer = r.bits(8);
        with.matrix = r.bits(8);
    }
    const uint32_t across = r.bits(14);
    r.flag();
    const uint32_t down = r.bits(14);
    if (!r.ok()) return;                                // cut: the header is good without it
    info = with;
    if (across != 0 && down != 0) {
        width = across;
        height = down;
    }
}
}  // namespace

bool read_mpeg2(std::span<const uint8_t> stream, StreamInfo& out) {
    StartCodes codes(stream);
    Section section;
    do {
        if (!codes.next(section)) return false;
    } while (section.code != mpeg::SequenceHeader);

    Header h;
    if (!read_header(section.body, h) || !codes.next(section)) return false;    // what follows the header decides what it is, so something has to
    StreamInfo info;
    info.fixed_rate = true;
    const bool extended = section.code == mpeg::Extension && !section.body.empty() && section.body[0] >> 4 == mpeg::SequenceExtension;
    if (extended) {
        if (!read_extension(section.body, h, info)) return false;
    } else {
        if (section.code == mpeg::Extension) return false;                      // it begins like MPEG-2, but the part with the size is cut or damaged
        info.reorder_frames = 1;
        info.reference_frames = 2;
        if (h.rate < 9) set_ratio(kRates[h.rate][0], kRates[h.rate][1], info.rate_numerator, info.rate_denominator);
    }
    if (h.width == 0 || h.height == 0) return false;

    info.crop_width = h.width;
    info.crop_height = h.height;
    info.width = (h.width + 15) / 16 * 16;
    info.height = info.interlaced ? (h.height + 31) / 32 * 32 : (h.height + 15) / 16 * 16;      // 6.3.3: both fields have whole macroblocks

    if (info.width / 16 * (info.height / 16) > kMostMacroblocks) return false;

    uint32_t seen_width = h.width, seen_height = h.height;
    if (extended)
        while (codes.next(section) && (section.code == mpeg::Extension || section.code == mpeg::UserData))
            if (section.code == mpeg::Extension && !section.body.empty() && section.body[0] >> 4 == mpeg::SequenceDisplayExtension)
                read_display_extension(section.body, info, seen_width, seen_height);
    if (h.aspect == 1) info.sample_width = info.sample_height = 1;
    else if (extended && h.aspect < 5) set_ratio(uint64_t(kShapes[h.aspect][0]) * seen_height, uint64_t(kShapes[h.aspect][1]) * seen_width, info.sample_width, info.sample_height);
    out = info;
    return true;
}

}  // namespace nue::legacy::host_video
