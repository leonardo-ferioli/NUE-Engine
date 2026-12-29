#include "h264/nal.hpp"

namespace nue::legacy::host_video::h264 {

bool as_nal(const Section& section, Nal& out) {
    if (section.code & 0x80) return false;              // forbidden_zero_bit
    out.type = section.code & 31;
    out.reference = (section.code & 0x60) != 0;
    out.body = section.body;
    while (!out.body.empty() && out.body.back() == 0) out.body = out.body.first(out.body.size() - 1);       // a unit never ends in a zero byte
    return true;
}

}  // namespace nue::legacy::host_video::h264
