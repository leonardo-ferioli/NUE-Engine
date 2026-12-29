#include "subcode.hpp"

#include "../flash/crc16.hpp"
#include "layout.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::dreamcast::system::gdrom {

uint32_t subcode(Unit& unit, unsigned form, uint8_t out[kSubcodeBytes]) {
    static constexpr uint32_t kLengths[] = {kSubcodeBytes, 14, 24, 24};
    if (form > 3) return 0;
    const uint32_t length = kLengths[form];
    std::memset(out, 0, length);
    out[1] = unit.audio_code();
    out[3] = uint8_t(length);

    const uint32_t fad = unit.fad();
    const GdTrack* t = unit.disc() ? track_at(*unit.disc(), fad) : nullptr;
    const uint8_t number = t ? t->number : uint8_t(0), control = uint8_t(t ? t->control << 4 | 1 : 1);
    const uint32_t passed = t && fad > t->first ? fad - t->first : 0;
    switch (form) {
        case 0: {
            const Msf in_track = to_msf(passed), on_disc = to_msf(fad);
            uint8_t q[12] = {control, bcd(number), 1, bcd(in_track.minute), bcd(in_track.second), bcd(in_track.frame), 0, bcd(on_disc.minute), bcd(on_disc.second), bcd(on_disc.frame)};
            const uint16_t check = crc16(q, 10, 0);
            q[10] = uint8_t(check >> 8);
            q[11] = uint8_t(check);
            for (uint32_t bit = 0; bit < 96; ++bit) out[4 + bit] = q[bit / 8] & 0x80 >> bit % 8 ? 0x40 : 0;                  // channel Q; no disc image has the others
            break;
        }
        case 1:
            out[4] = control;
            out[5] = number;
            out[6] = 1;
            for (unsigned i = 0; i < 3; ++i) {
                out[7 + i] = uint8_t(passed >> (16 - 8 * i));
                out[11 + i] = uint8_t(fad >> (16 - 8 * i));
            }
            break;
        case 2:                                                    // nobody wrote it down: byte 8 says that what follows is not one
            out[4] = 2;
            std::fill_n(out + 9, 13, uint8_t('0'));
            break;
        default:
            out[4] = 3;
            out[5] = control;
            out[6] = number;
            std::fill_n(out + 9, 12, uint8_t('0'));
            break;
    }
    return length;
}

}  // namespace nue::legacy::dreamcast::system::gdrom
