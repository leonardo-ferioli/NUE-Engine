// The formats of an output port (port.hpp).
#include "out/port.hpp"

namespace nue::legacy::ps4::audio {

bool read_format(uint32_t parameter, PortFormat& out) {
    switch (parameter & 0xFF) {
    case 0: out.sample = Sample::S16; out.channels = 1; out.standard_order = false; return true;
    case 1: out.sample = Sample::S16; out.channels = 2; out.standard_order = false; return true;
    case 2: out.sample = Sample::S16; out.channels = 8; out.standard_order = false; return true;
    case 3: out.sample = Sample::Float; out.channels = 1; out.standard_order = false; return true;
    case 4: out.sample = Sample::Float; out.channels = 2; out.standard_order = false; return true;
    case 5: out.sample = Sample::Float; out.channels = 8; out.standard_order = false; return true;
    case 6: out.sample = Sample::S16; out.channels = 8; out.standard_order = true; return true;
    case 7: out.sample = Sample::Float; out.channels = 8; out.standard_order = true; return true;
    default: return false;
    }
}
bool valid_grain(uint32_t frames) { return frames >= 256 && frames <= 2048 && frames % 256 == 0; }

}  // namespace nue::legacy::ps4::audio
