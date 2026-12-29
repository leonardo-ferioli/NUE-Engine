// Forms that are known and not read here, so that the message says more than "not a disc".
#include "image/forms.hpp"

#include <cstring>

namespace nue::legacy::disc {
namespace {

struct Form { const char* magic; size_t length; const char* says; };
constexpr Form kForms[] = {
    {"MComprHD", 8, "a compressed image of MAME (.chd), which this module does not read: `chdman extractcd` or `extractdvd` makes .cue and .bin or .iso of it"},
    {"ZISO", 4, "an image compressed with LZ4 (.zso), which is not read: unpack it to .iso, or make a .cso"},
    {"JISO", 4, "a compressed image (.jso), which is not read: unpack it to .iso, or make a .cso"},
    {"DAX\0", 4, "a compressed image (.dax), which is not read: unpack it to .iso, or make a .cso"},
    {"ECM\0", 4, "an image without its error correction (.ecm), which is not read: `unecm` makes the .bin of it"},
    {"MEDIA DESCRIPTOR", 16, "the description of an Alcohol image (.mds), which is not read: make .cue and .bin of it"},
    {"PK\3\4", 4, "an archive: unpack it first"},
    {"7z\xBC\xAF\x27\x1C", 6, "an archive: unpack it first"},
    {"Rar!", 4, "an archive: unpack it first"},
};

// The package of the PSP: 8 offsets from 8 on, the last of which is that of the part where a disc is.
std::string name_package(Source& file) {
    uint8_t offset[4], magic[8];
    if (file.size() >= 40 && file.read(36, offset, sizeof offset) && uint64_t(little32(offset)) + sizeof magic <= file.size() && file.read(little32(offset), magic, sizeof magic)) {
        if (std::memcmp(magic, "NPUMDIMG", 8) == 0) return "a PSP disc from the store, encrypted: it is not read, and no keys are here";
        if (std::memcmp(magic, "PSISOIMG", 8) == 0 || std::memcmp(magic, "PSTITLEI", 8) == 0) return "a PlayStation disc in a package of the PSP (.pbp), compressed and often encrypted, which is not read";
    }
    return "a package of the PSP (.pbp), which is a program and not a disc";
}

}  // namespace

std::string name_other_form(Source& file) {
    char head[16];
    if (!file.read(0, head, sizeof head)) return {};               // a short file has zeros behind its end
    for (const Form& form : kForms) if (std::memcmp(head, form.magic, form.length) == 0) return form.says;
    if (std::memcmp(head, "\0PBP", 4) == 0) return name_package(file);
    if (std::memcmp(head, "NPUMDIMG", 8) == 0) return "a PSP disc from the store, encrypted: it is not read, and no keys are here";
    return {};
}

}  // namespace nue::legacy::disc
