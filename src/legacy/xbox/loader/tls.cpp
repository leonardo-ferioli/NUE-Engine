// The directory of thread-local storage. The console's kernel does not read it: it gives a new thread as many zero bytes as the title asks for, and the title's start code
// copies the data there and writes the index. So nothing is done with it here, but addresses that would make that code write elsewhere are found.
#include "reader.hpp"

namespace nue::legacy::xbox::loader {
namespace {
constexpr uint32_t kDirectory = 24;                                 // bytes
constexpr unsigned kMostCallbacks = 256;
}  // namespace

bool read_tls(Reader& r, Xbe& x, std::string* error) {
    if (!x.tls_directory) return true;
    const uint64_t at = in_file(x, x.tls_directory, kDirectory);
    if (at == kNowhere) return fail(error, "its TLS directory is not in the file");
    XbeTls& t = x.tls;
    t.data_begin = r.u32(at);
    t.data_end = r.u32(at + 4);
    t.index = r.u32(at + 8);
    t.callbacks_address = r.u32(at + 12);
    t.zero_fill = r.u32(at + 16);
    t.characteristics = r.u32(at + 20);

    const auto in_image = [&](uint32_t address, uint32_t bytes) { return address >= x.base && address - x.base <= x.image_size && bytes <= x.image_size - (address - x.base); };
    if (t.data_end < t.data_begin || (t.data_end > t.data_begin && !in_image(t.data_begin, t.data_end - t.data_begin))) return fail(error, "its TLS data are outside the image");
    if (t.index && !in_image(t.index, 4)) return fail(error, "its TLS index is outside the image");

    // The SDK's start code calls none, other tools' may. The list ends with a zero; what is no address of code ends it as well.
    const auto is_code = [&](uint32_t address) {
        for (const XbeSection& s : x.sections) if ((s.flags & kSectionExecutable) && address - s.address < s.file_size) return true;
        return false;
    };
    for (uint32_t slot = t.callbacks_address; slot && t.callbacks.size() < kMostCallbacks; slot += 4) {
        const uint64_t place = in_file(x, slot, 4);
        const uint32_t function = place == kNowhere ? 0 : r.u32(place);
        if (!is_code(function)) break;
        t.callbacks.push_back(function);
    }
    return true;
}

bool tls_at_start(const Xbe& x) {
    if (!x.tls_directory) return true;
    const auto there = [&](uint32_t address, uint32_t bytes) {
        const auto holds = [&](uint32_t begin, uint32_t size) { return address - begin < size && bytes <= size - (address - begin); };
        if (holds(x.base, x.headers_size)) return true;
        for (const XbeSection& s : x.sections) if ((s.flags & kSectionPreload) && holds(s.address, s.size)) return true;
        return false;
    };
    const XbeTls& t = x.tls;
    return there(x.tls_directory, kDirectory) && (t.data_begin == t.data_end || there(t.data_begin, t.data_end - t.data_begin)) && (!t.index || there(t.index, 4));
}

}  // namespace nue::legacy::xbox::loader
