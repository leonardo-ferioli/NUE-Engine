#include "mpeg/unit.hpp"

#include "bits/start_codes.hpp"
#include "mpeg/codes.hpp"

namespace nue::legacy::host_video::mpeg {

Unit read_unit_mpeg4(std::span<const uint8_t> unit) {
    static constexpr UnitType kTypes[4] = {UnitType::I, UnitType::P, UnitType::B, UnitType::P};        // the last one moves the whole picture (a sprite)
    Unit out;
    StartCodes codes(unit);
    Section section;
    while (codes.next(section)) {
        out.anything = true;
        if (section.code >= FirstLayer && section.code <= LastLayer) {
            if (read_mpeg4(section.onwards, out.info)) out.sized = true;
            else out.damaged = true;
        } else if (section.code == VideoObjectPlane && out.type == UnitType::Unknown) {
            if (section.body.empty()) out.damaged = true;
            else out.type = kTypes[section.body[0] >> 6];
        }
    }
    return out;
}

}  // namespace nue::legacy::host_video::mpeg
