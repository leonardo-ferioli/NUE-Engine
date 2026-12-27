#include "nue_legacy/xbox/system/launch.hpp"
#include "xe/xe.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system {
namespace {
constexpr uint32_t kLaunchDataPage = 164;

// Whether `path` begins with the device, and what follows it: with a '\' in front, or nothing.
bool on_device(std::string_view path, std::string_view device, std::string_view& rest) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    if (path.size() < device.size() || !std::equal(device.begin(), device.end(), path.begin(), [&](char a, char b) { return lower(a) == lower(b); })) return false;
    rest = path.substr(device.size());
    return rest.empty() || rest[0] == '\\';
}
std::string with_slashes(std::string_view path) {
    std::string s(path);
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}
}  // namespace

bool next_title(const SystemConfig& config, std::string_view launch, NextTitle& next) {
    std::string path;
    for (char c : launch) {
        if (c == ';' || c == '/') c = '\\';
        if (c != '\\' || path.empty() || path.back() != '\\') path += c;        // the ';' often stands behind a '\'
    }
    if (path.empty() || path.back() == '\\') return false;
    std::string_view rest;
    for (const std::string_view disc : {"\\Device\\CdRom0", "\\??\\D:", "D:"}) {
        if (!on_device(path, disc, rest) || rest.empty()) continue;
        next.executable = with_slashes(rest.substr(1));
        next.file = config.disc + next.executable;
        return true;
    }
    if (!on_device(path, "\\Device\\Harddisk0", rest) || rest.empty()) return false;
    constexpr std::string_view kPartition = "\\partition";
    const size_t file = rest.find('\\', 1);
    if (file == std::string_view::npos || file != kPartition.size() + 1 || rest[file - 1] < '1' || rest[file - 1] > '5') return false;
    std::string_view number;
    std::string_view name = rest.substr(0, file - 1);
    if (!on_device(name, kPartition, number)) return false;
    next.executable = path;
    next.file = config.hard_disk + "Partition" + rest[file - 1] + with_slashes(rest.substr(file));
    return true;
}

namespace xe {

// A console that was switched on has no page. After a quick restart the page of the executable before lies where it was; here it is a new one with the same bytes, which the title may
// free as if it had allocated it.
void add_launch(Kernel& k) {
    const std::vector<uint8_t>& data = k.config.launch_data;
    uint32_t& pointer = *k.ptr<uint32_t>(k.add_variable(kLaunchDataPage, 4));
    if (data.empty()) return;
    pointer = k.memory().allocate_contiguous(sizeof(LaunchDataPage));
    if (pointer) std::memcpy(k.ptr<uint8_t>(pointer), data.data(), std::min(data.size(), sizeof(LaunchDataPage)));
}

std::string hand_over_launch_data(Kernel& k) {
    const uint32_t page = *k.variable<uint32_t>(kLaunchDataPage);
    if (!page) return {};
    if (!k.memory().mapped(page, sizeof(LaunchDataPage))) { k.bridge.log("xbox: LaunchDataPage points at " + Kernel::hex(page) + ", where no memory is"); return {}; }
    if (k.config.on_launch_data) k.config.on_launch_data({k.ptr<uint8_t>(page), sizeof(LaunchDataPage)});
    return k.text_at(page + uint32_t(offsetof(LaunchDataPage, Path)), sizeof(LaunchDataPage::Path));
}

}  // namespace xe
}  // namespace nue::legacy::xbox::system
