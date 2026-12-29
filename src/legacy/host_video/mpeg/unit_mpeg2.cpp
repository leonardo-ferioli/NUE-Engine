#include "mpeg/unit.hpp"

#include "bits/bit_reader.hpp"
#include "bits/start_codes.hpp"
#include "mpeg/codes.hpp"

namespace nue::legacy::host_video::mpeg {
namespace {
UnitType read_picture_header(std::span<const uint8_t> body, uint32_t& number) {        // 6.2.3
    BitReader r(body, Escapes::None);
    number = r.bits(10);
    switch (r.bits(3)) {                                // 0 when it is cut
    case 1: case 4: return UnitType::I;                 // 4: MPEG-1's pictures of flat blocks, for winding
    case 2: return UnitType::P;
    case 3: return UnitType::B;
    default: return UnitType::Unknown;
    }
}

uint32_t read_structure(std::span<const uint8_t> body) {                        // 6.2.3.1
    BitReader r(body, Escapes::None);
    r.skip(4 + 4 * 4 + 2);                              // its number, f_code, intra_dc_precision
    return r.bits(2);
}
}  // namespace

Unit read_unit_mpeg2(std::span<const uint8_t> unit) {
    Unit out;
    StartCodes codes(unit);
    Section section;
    uint32_t fields = 0;
    while (codes.next(section)) {
        out.anything = true;
        if (section.code == SequenceHeader) {
            if (read_mpeg2(section.onwards, out.info)) out.sized = true;
            else out.damaged = true;
        } else if (section.code == PictureHeader) {
            uint32_t number = 0;
            const UnitType type = read_picture_header(section.body, number);
            if (type == UnitType::Unknown) out.damaged = true;
            else if (out.type == UnitType::Unknown) {   // a second header is the other field's
                out.type = type;
                out.number = number;
            }
        } else if (section.code == Extension) {
            if (out.type != UnitType::Unknown && !section.body.empty() && section.body[0] >> 4 == PictureCodingExtension) fields |= read_structure(section.body);
        } else if (section.code >= FirstSlice && section.code <= LastSlice && out.type == UnitType::Unknown) {
            out.damaged = true;                         // whose slice is this?
        }
    }
    if (fields != 0) out.fields = fields;               // MPEG-1 has only frames
    return out;
}

}  // namespace nue::legacy::host_video::mpeg
