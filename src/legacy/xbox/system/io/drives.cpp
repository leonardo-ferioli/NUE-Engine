// The drives that are there when a title begins, under the names of the kernel. The drive letters are the title's business: the SDK's start code links T:, U: and Z: to directories of the
// hard disk. Only D: is there before, because the kernel makes it when it starts an executable: it is the directory the executable came from.
//
//   \Device\CdRom0                     the disc, SystemConfig::disc; read only
//   \Device\Harddisk0\Partition0       the whole disk without a file system: its first sectors are the file `Partition0.bin` of SystemConfig::hard_disk
//   \Device\Harddisk0\Partition1       E: of the dashboard, with the saves (UDATA) and the titles' own files (TDATA): the folder `Partition1`
//   \Device\Harddisk0\Partition2       the dashboard itself
//   \Device\Harddisk0\Partition3 to 5  the caches, one of which is a title's Z:
#include "io/devices.hpp"
#include "io/volume.hpp"
#include "xe/xe.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint64_t kDiscBytes = 3'820'880ull * 2048;                // two layers
constexpr struct { uint64_t start, sectors; } kLayout[kPartitions] = {
    {0, 0xEE8AB0}, {0x55F400, 0x9896B0}, {0x465400, 0xFA000}, {0x400, 0x177000}, {0x177400, 0x177000}, {0x2EE400, 0x177000},
};

std::string folder(std::string path) {
    if (path.size() > 1 && path.back() == '/' && path[path.size() - 2] != ':') path.pop_back();
    return path;
}
void mount(Kernel& k, std::unique_ptr<Volume> v, const std::string& path) {
    const bool disc = v->kind == Volume::Kind::Disc;
    v->device = create_device(k, {.driver = disk_driver(k), .type = disc ? kDeviceCdRom : kDeviceDisk, .sector = v->sector, .flags = v->kind == Volume::Kind::Raw ? uint32_t(kRawMountOnly) : 0u});
    k.objects.insert_path(v->device, path);
    k.objects.dereference(v->device);
    k.state<Drives>().volumes.push_back(std::move(v));
}
void link(Kernel& k, const char* name, const std::string& target) {
    const uint32_t body = k.objects.create(ObjectType::SymbolicLink, sizeof(AnsiString) + 4, std::make_shared<SymbolicLink>(SymbolicLink{target}));
    k.objects.insert_path(body, name);
    k.objects.dereference(body);
}

// Where the running executable lies. The page that the one before left has it as that one said it, `\Device\CdRom0\extra;level2.xbe`: what stands before the ';' is D:.
std::string home(Kernel& k) {
    const std::vector<uint8_t>& page = k.config.launch_data;
    if (page.size() == sizeof(xe::LaunchDataPage)) {
        std::string path(sizeof(xe::LaunchDataPage::Path), '\0');
        std::memcpy(path.data(), page.data() + offsetof(xe::LaunchDataPage, Path), path.size());
        path.resize(std::min(path.find('\0'), path.size()));
        if (const size_t end = path.find(';'); end != std::string::npos && end && path[0] == '\\') return path[end - 1] == '\\' ? path.substr(0, end - 1) : path.substr(0, end);
    }
    std::string path = k.config.executable;
    for (char& c : path) if (c == '/') c = '\\';
    if (path.empty() || path[0] != '\\') path = "\\Device\\CdRom0\\" + path;
    return path.substr(0, path.rfind('\\'));
}
}  // namespace

void mount_drives(Kernel& k) {
    auto disc = std::make_unique<Volume>();
    disc->kind = Volume::Kind::Disc;
    disc->folder = folder(k.config.disc);
    disc->sector = 2048;
    disc->bytes = kDiscBytes;
    mount(k, std::move(disc), "\\Device\\CdRom0");

    const uint32_t disk = k.objects.create(ObjectType::Directory, 44);
    k.objects.insert_path(disk, "\\Device\\Harddisk0");
    k.objects.dereference(disk);
    for (uint32_t n = 0; n < kPartitions; ++n) {
        auto v = std::make_unique<Volume>();
        v->kind = n ? Volume::Kind::Fatx : Volume::Kind::Raw;
        v->number = n;
        v->folder = k.config.hard_disk + "Partition" + std::to_string(n) + (n ? "" : ".bin");
        v->start = kLayout[n].start * 512;
        v->bytes = kLayout[n].sectors * 512;
        mount(k, std::move(v), "\\Device\\Harddisk0\\Partition" + std::to_string(n));
    }
    link(k, "\\??\\CdRom0:", "\\Device\\CdRom0");
    link(k, "\\??\\D:", home(k));
}

}  // namespace nue::legacy::xbox::system::io
