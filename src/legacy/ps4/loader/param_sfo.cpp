// param.sfo (param_sfo.hpp): a header, entries of 16 bytes, a table of keys and a table of values.
#include "nue_legacy/ps4/loader/param_sfo.hpp"

#include <cstring>

namespace nue::legacy::ps4::loader {
namespace {
struct Header { uint32_t magic, version, keys, values, entries; };
struct Entry { uint16_t key, format; uint32_t length, room, value; };
static_assert(sizeof(Header) == 20 && sizeof(Entry) == 16);
constexpr uint32_t kMagic = 0x46535000;                // "\0PSF"
enum : uint16_t { kTextRaw = 0x0004, kText = 0x0204, kNumber = 0x0404 };
}  // namespace

bool parse_param_sfo(std::span<const uint8_t> file, ParamSfo& out, std::string& error) {
    out = {};
    Header h;
    if (file.size() < sizeof h) { error = "param.sfo is too short"; return false; }
    std::memcpy(&h, file.data(), sizeof h);
    if (h.magic != kMagic) { error = "not a param.sfo"; return false; }
    if (h.entries > (file.size() - sizeof h) / sizeof(Entry) || h.keys > file.size() || h.values > file.size()) { error = "param.sfo is damaged"; return false; }
    for (uint32_t i = 0; i < h.entries; ++i) {
        Entry e;
        std::memcpy(&e, file.data() + sizeof h + i * sizeof e, sizeof e);
        const uint64_t key = uint64_t(h.keys) + e.key, value = uint64_t(h.values) + e.value;
        if (key >= file.size() || value > file.size() || e.length > file.size() - value) { error = "param.sfo is damaged"; return false; }
        const char* name = reinterpret_cast<const char*>(file.data() + key);
        const std::string text(name, strnlen(name, file.size() - key));
        if (e.format == kNumber && e.length >= 4) { uint32_t v; std::memcpy(&v, file.data() + value, 4); out.numbers[text] = v; }
        else if (e.format == kText || e.format == kTextRaw) { const char* s = reinterpret_cast<const char*>(file.data() + value); out.texts[text] = std::string(s, strnlen(s, e.length)); }
    }
    return true;
}

}  // namespace nue::legacy::ps4::loader
