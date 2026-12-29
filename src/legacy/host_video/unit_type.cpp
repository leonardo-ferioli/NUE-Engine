#include "nue_legacy/host_video/decoder.hpp"

#include "h264/slice.hpp"
#include "mpeg/unit.hpp"

namespace nue::legacy::host_video {
namespace {
UnitType h264_type(std::span<const uint8_t> unit) {
    StartCodes codes(unit);
    Section section;
    h264::Nal nal;
    while (codes.next(section))
        if (h264::as_nal(section, nal) && nal.slice()) return h264::slice_type(nal);
    return UnitType::Unknown;
}
}  // namespace

UnitType unit_type(Codec codec, std::span<const uint8_t> unit) {
    switch (codec) {
    case Codec::H264: return h264_type(unit);
    case Codec::Mpeg2: return mpeg::read_unit_mpeg2(unit).type;
    case Codec::DivX: return mpeg::read_unit_mpeg4(unit).type;
    }
    return UnitType::Unknown;
}

}  // namespace nue::legacy::host_video
