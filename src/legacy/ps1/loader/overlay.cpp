#include "nue_legacy/ps1/loader/overlay.hpp"

#include "nue_legacy/ps1/ps1.hpp"

#include <cinttypes>
#include <cstdio>
#include <string_view>

namespace nue::legacy::ps1 {

namespace {
bool refuse(std::string* error, std::string text) {
    if (error) *error = std::move(text);
    return false;
}

// Decimal or 0x..., nothing else, and not more than `largest`.
bool number(std::string_view text, uint64_t largest, uint64_t* out) {
    unsigned base = 10;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) { base = 16; text.remove_prefix(2); }
    if (text.empty()) return false;
    uint64_t value = 0;
    for (const char c : text) {
        unsigned digit;
        if (c >= '0' && c <= '9') digit = unsigned(c - '0');
        else if (c >= 'a' && c <= 'f') digit = unsigned(c - 'a') + 10;
        else if (c >= 'A' && c <= 'F') digit = unsigned(c - 'A') + 10;
        else return false;
        if (digit >= base || value > (largest - digit) / base) return false;
        value = value * base + digit;
    }
    *out = value;
    return true;
}

std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof text, "%08" PRIX32, v);
    return text;
}
}  // namespace

bool parse_overlay(const std::string& text, Overlay* out, std::string* error) {
    Overlay o;
    const size_t equals = text.find('=');
    if (equals == std::string::npos || !equals) return refuse(error, "\"" + text + "\" has no name: an overlay is name=FILE,offset,size,address,key");
    o.name = text.substr(0, equals);
    if (o.name.find_first_of("/\\:*?\"<>|") != std::string::npos) return refuse(error, "\"" + o.name + "\" cannot be the name of an overlay: a file will be called like it");
    std::string_view rest = std::string_view(text).substr(equals + 1);
    static constexpr const char* kFields[4] = {"key", "address", "size", "offset"};
    uint64_t values[4] = {};
    for (unsigned i = 0; i < 4; ++i) {                                       // from the end, because of the commas in a path
        const size_t comma = rest.rfind(',');
        if (comma == std::string_view::npos) return refuse(error, "the overlay " + o.name + " needs a file and four numbers: name=FILE,offset,size,address,key");
        const std::string_view field = rest.substr(comma + 1);
        if (!number(field, i ? UINT32_MAX : UINT64_MAX, &values[i])) return refuse(error, "\"" + std::string(field) + "\" cannot be the " + kFields[i] + " of the overlay " + o.name);
        rest = rest.substr(0, comma);
    }
    if (rest.empty()) return refuse(error, "the overlay " + o.name + " names no file");
    o.file = std::string(rest);
    o.key = values[0];
    o.address = uint32_t(values[1]);
    o.size = uint32_t(values[2]);
    o.offset = uint32_t(values[3]);
    if (out) *out = std::move(o);
    return true;
}

bool program_from_overlay(const Overlay& overlay, std::span<const uint8_t> file, mips::Program* out, std::string* error) {
    if (overlay.offset >= file.size()) return refuse(error, "the overlay " + overlay.name + " begins at " + std::to_string(overlay.offset) + ", and " + overlay.file + " has " + std::to_string(file.size()) + " bytes");
    const uint64_t left = file.size() - overlay.offset, size = overlay.size ? overlay.size : left;
    if (size > left) return refuse(error, "the overlay " + overlay.name + " has " + std::to_string(size) + " bytes, and " + overlay.file + " only " + std::to_string(left) + " from there");
    const uint32_t view = overlay.address & ~0x1FFFFFFFu;
    if ((overlay.address & 3) || (view != 0 && view != 0x80000000u && view != 0xA0000000u) || Memory::fold(overlay.address) + size > kRamBytes)
        return refuse(error, "the overlay " + overlay.name + " goes to " + hex(overlay.address) + " and has " + std::to_string(size) + " bytes: that is not in the console's 2 MiB of memory, or no address of an instruction");
    mips::Program p;
    p.profile = mips::Profile::r3000a;
    p.name = overlay.name;                                                   // no entry point: nobody but the project knows where the game enters it
    mips::ProgramSection s;
    s.name = overlay.name;
    s.address = overlay.address;
    s.size = uint32_t(size);
    s.bytes.assign(file.begin() + overlay.offset, file.begin() + overlay.offset + std::ptrdiff_t(size));
    s.code = s.writable = true;
    s.key = overlay.key;
    p.sections.push_back(std::move(s));
    if (out) *out = std::move(p);
    return true;
}

}  // namespace nue::legacy::ps1
