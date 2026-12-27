// The format is described by the xdvdfs crate (antangelo/xdvdfs, MIT), `layout/`. Nothing is copied from it.
#include "xdvdfs_table.hpp"

#include "nue_legacy/xbox/loader/xdvdfs.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::loader {
namespace {
constexpr uint32_t kHead = 14, kNoChild = 0xFFFF;

uint32_t u16(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return u16(p) | u16(p + 2) << 16; }
bool filled(std::span<const uint8_t> bytes, uint8_t with) { return std::all_of(bytes.begin(), bytes.end(), [with](uint8_t b) { return b == with; }); }

// Where the entry is that an offset leads to: past the filling of a sector it is at the beginning of the next one.
uint32_t past_filling(std::span<const uint8_t> table, uint32_t at) {
    while (at < table.size()) {
        const uint32_t end = uint32_t(std::min<size_t>(table.size(), (at / kDiscSector + 1) * size_t(kDiscSector)));
        if (!filled(table.subspan(at, std::min(kHead, end - at)), 0xFF)) return at;
        at = end;
    }
    return at;
}

// A name with a separator or a device in it would lead out of the folder that a disc is extracted to.
bool is_name(const std::string& s) {
    return s != "." && s != ".." && std::none_of(s.begin(), s.end(), [](char c) { return uint8_t(c) < 0x20 || c == '/' || c == '\\' || c == ':'; });
}
}  // namespace

bool read_table(std::span<const uint8_t> table, std::vector<TableEntry>& entries, std::string& why) {
    std::vector<bool> seen(table.size() / 4 + 1);
    std::vector<uint32_t> next{0};
    while (!next.empty()) {
        const uint32_t at = past_filling(table, next.back());
        next.pop_back();
        if (at >= table.size()) continue;
        if (seen[at / 4]) { why = "leads to one of its entries twice"; return false; }
        seen[at / 4] = true;
        const std::span<const uint8_t> rest = table.subspan(at);
        if (rest.size() < kHead) { why = "ends inside an entry"; return false; }
        if (filled(rest.first(kHead), 0)) continue;                                     // some tools leave the table of an empty directory at zero
        const uint32_t length = rest[13];
        if (length == 0 || length > rest.size() - kHead) { why = "has an entry without its name"; return false; }
        TableEntry entry{std::string(reinterpret_cast<const char*>(rest.data() + kHead), length), u32(&rest[4]), u32(&rest[8]), rest[12]};
        if (!is_name(entry.name)) { why = "has an entry whose name is none"; return false; }
        for (const uint32_t child : {u16(&rest[2]), u16(&rest[0])}) {
            if (child == 0 || child == kNoChild) continue;
            if (child * 4 >= table.size()) { why = "points outside itself"; return false; }
            next.push_back(child * 4);
        }
        entries.push_back(std::move(entry));
    }
    return true;
}

}  // namespace nue::legacy::xbox::loader
