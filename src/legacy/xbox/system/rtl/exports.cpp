#include "rtl/rtl.hpp"

namespace nue::legacy::xbox::system {

void add_rtl(Kernel& k) {
    using namespace rtl;
    Exports& e = k.bridge.exports();
    add_letters(e);
    add_ansi_strings(e);
    add_unicode_strings(e);
    add_conversions(e);
    add_integers(e);
    add_memory(e);
    add_arithmetic(e);
    add_time_fields(e);
    add_status(e);
    add_critical_sections(e);
    add_print(e);
}

}  // namespace nue::legacy::xbox::system
