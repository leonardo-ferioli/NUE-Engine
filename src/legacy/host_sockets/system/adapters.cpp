// The list of interfaces in order, and the text of two files.
#include "system/adapters.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <utility>

namespace nue::legacy::host_sockets::host {
namespace {
std::string_view cut(std::string_view& text, std::string_view separators) {       // the next word or line; `text` keeps the rest
    const size_t start = text.find_first_not_of(separators);
    if (start == text.npos) { text = {}; return {}; }
    text.remove_prefix(start);
    const size_t end = std::min(text.find_first_of(separators), text.size());
    const std::string_view word = text.substr(0, end);
    text.remove_prefix(end);
    return word;
}
bool number(std::string_view s, uint32_t& out, int base) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return !s.empty() && r.ptr == s.data() + s.size() && r.ec == std::errc();
}
}  // namespace

void sort_by_use(std::vector<Interface>& list) {
    const auto rank = [](const Interface& i) { return i.loopback ? 3 : !i.up ? 2 : i.gateway ? 0 : 1; };
    std::stable_sort(list.begin(), list.end(), [&](const Interface& a, const Interface& b) { return rank(a) < rank(b); });
}

// Iface Destination Gateway Flags RefCnt Use Metric Mask MTU Window IRTT: addresses are the four bytes in memory, printed as one number of this machine.
std::vector<Route> default_routes(std::string_view table) {
    std::vector<std::pair<uint32_t, Route>> found;
    cut(table, "\n");                                       // the line with the names of the columns
    while (!table.empty()) {
        std::string_view line = cut(table, "\n"), words[8];
        for (auto& w : words) w = cut(line, " \t");
        uint32_t destination, gateway, flags, metric, mask;
        if (!number(words[1], destination, 16) || !number(words[2], gateway, 16) || !number(words[3], flags, 16) || !number(words[6], metric, 10) || !number(words[7], mask, 16)) continue;
        constexpr uint32_t kUp = 1, kGateway = 2;
        if (destination || mask || (flags & (kUp | kGateway)) != (kUp | kGateway)) continue;
        uint8_t b[4];
        std::memcpy(b, &gateway, 4);
        found.push_back({metric, {std::string(words[0]), uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3]}});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Route> routes;
    for (auto& f : found) routes.push_back(std::move(f.second));
    return routes;
}

std::vector<Address> name_servers_of(std::string_view text) {
    std::vector<Address> list;
    while (!text.empty()) {
        std::string_view line = cut(text, "\r\n");
        Address a;
        if (cut(line, " \t") == "nameserver" && parse(cut(line, " \t"), a)) list.push_back(a);
    }
    return list;
}

}  // namespace nue::legacy::host_sockets::host
