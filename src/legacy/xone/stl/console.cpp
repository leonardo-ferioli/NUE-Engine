// std::cout: a complete basic_ostream over the C runtime's standard output, which goes to NUE's log by lines.
#include "stl/stl.hpp"

#include <iterator>

namespace nue::legacy::xone::stl {
namespace {
int32_t put_character(Buffer<char>*, int32_t ch) {
    if (ch == -1) return 0;
    const char byte = char(ch);
    crt::write_output(&byte, 1);
    return uint8_t(byte);
}
int64_t put_all(Buffer<char>*, const char* from, int64_t n) { if (n > 0) crt::write_output(from, uint64_t(n)); return n > 0 ? n : 0; }

alignas(16) uint8_t g_output[0x70];
Stream* output() {
    static Buffer<char> buffer;
    static const bool ready = [] {
        construct_buffer(&buffer);
        const uint64_t* usual = buffer_functions<char>();
        buffer.vtable = cxx::functions(cxx::locator({{".?AV?$basic_filebuf@DU?$char_traits@D@std@@@std@@", 0}, {".?AV?$basic_streambuf@DU?$char_traits@D@std@@@std@@", 0}}),
            {usual[0], usual[1], usual[2], host<&put_character>("cout overflow"), usual[4], usual[5], usual[6], usual[7], usual[8], host<&put_all>("cout xsputn"), usual[10], usual[11], usual[12], usual[13], usual[14]});
        construct_output<char>(reinterpret_cast<Stream*>(g_output), &buffer);
        return true;
    }();
    (void)ready;
    return reinterpret_cast<Stream*>(g_output);
}
const Export kExports[] = {NUE_STL_DATA("?cout@std@@3V?$basic_ostream@DU?$char_traits@D@std@@@1@A", output())};
}  // namespace
void add_console() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
