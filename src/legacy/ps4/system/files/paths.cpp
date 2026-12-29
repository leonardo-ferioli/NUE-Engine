// Paths of the title (paths.hpp). They are cleaned as text before NUE sees them, so that nothing outside a mount can be reached.
#include "files/paths.hpp"
#include "files/devices.hpp"
#include "files/host.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/storage.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <utility>

namespace nue::legacy::ps4::system::files {
namespace {

constexpr char kWhereTitlesStart[] = "/app0";

// Whether this machine can have a file of that name. A backslash separates folders for NUE, and the others mean something of their own to Windows ("a:b" is a
// part of the file "a", and "a." is "a"): with them a title would reach another file than the one it named.
bool possible(std::string_view name) {
    if (name.find('\\') != std::string_view::npos) return false;
#if defined(_WIN32)
    for (const char c : name) if (static_cast<unsigned char>(c) < 0x20 || std::strchr("<>:\"|?*", c)) return false;
    if (name.back() == '.' || name.back() == ' ') return false;
#endif
    return true;
}

std::string key_of(const std::string& guest) { return guest == "/" ? std::string() : folded(guest); }       // as the table of mounts writes it

void put_in_mount(Place& p) {
    const std::string key = key_of(p.guest);
    p.mount = mount_of(key);
    if (!p.mount) return;
    p.is_mount = key.size() == p.mount->folded.size();
    p.host = p.mount->host;
    if (!p.is_mount) p.host.append(p.guest, p.mount->guest.size() + 1, std::string::npos);
}

int64_t blocks_for(uint64_t bytes) { return int64_t((bytes + 511) / 512); }

}  // namespace

int32_t find_place(const char* path, Place& out, const std::string& from) {
    out = Place{};
    if (!path) return kEFAULT;
    const size_t length = strnlen(path, size_t(kMaxPath));
    if (!length) return kENOENT;
    if (length >= size_t(kMaxPath)) return kENAMETOOLONG;
    const std::string_view text(path, length);
    std::string clean = text[0] == '/' ? std::string() : from.empty() ? std::string(kWhereTitlesStart) : from == "/" ? std::string() : from;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('/', at), text.size());
        const std::string_view name = text.substr(at, end - at);
        at = end + 1;
        if (name.empty() || name == ".") continue;
        if (name == "..") { clean.resize(clean.empty() ? 0 : clean.rfind('/')); continue; }           // above the top is the top
        if (name.size() > size_t(kMaxName)) return kENAMETOOLONG;
        if (!possible(name)) out.impossible = true;
        clean += '/';
        clean += name;
    }
    out.guest = clean.empty() ? "/" : std::move(clean);
    const std::string_view last = text.substr(text.rfind('/') == std::string_view::npos ? 0 : text.rfind('/') + 1);
    out.must_be_directory = last.empty() || last == "." || last == "..";
    put_in_mount(out);
    return 0;
}

Place place_of(const std::string& guest) {
    Place p;
    p.guest = guest;
    put_in_mount(p);
    return p;
}

std::string parent_of(const std::string& guest) {
    const size_t slash = guest.rfind('/');
    return slash == 0 || slash == std::string::npos ? "/" : guest.substr(0, slash);
}
std::string child_of(const std::string& guest, const std::string& name) { return guest == "/" ? "/" + name : guest + "/" + name; }
bool same_file(const std::string& a, const std::string& b) { return folded(a) == folded(b); }

int32_t look(const Place& p, Info& out) {
    out = Info{};
    if (p.mount) {
        nue_stat st{};
        st.struct_size = sizeof st;
        if (!p.impossible && nue_vfs_stat(p.host.c_str(), &st) >= 0) {
            out.kind = st.kind == NUE_ENTRY_DIRECTORY ? Kind::Directory : Kind::File;
            out.size = out.kind == Kind::File ? st.size : 0;
            out.modified_ms = st.modified_unix_ms;
            out.read_only = out.kind == Kind::File && st.read_only;
        } else if (p.is_mount) {
            out.kind = Kind::Directory;                                  // nothing has been made in it yet
        }
    }
    if (out.kind == Kind::None) {
        if (p.guest == "/" || p.guest == "/dev" || !mounts_below(key_of(p.guest)).empty()) out.kind = Kind::Directory;
        else if (is_device(p.guest)) out.kind = Kind::Device;
    }
    if (out.kind == Kind::None) {
        if (p.is_mount || p.guest == "/") return kENOENT;
        Info above;
        const int32_t error = look(place_of(parent_of(p.guest)), above);
        return error ? error : above.kind == Kind::Directory ? kENOENT : kENOTDIR;
    }
    if (p.must_be_directory && out.kind != Kind::Directory) return kENOTDIR;
    return 0;
}

void list(const Place& p, const std::function<void(const Entry&)>& entry) {
    if (p.guest == "/dev") { for_each_device([&](const char* name) { entry({name, Kind::Device}); }); return; }
    const std::vector<std::string> mounted = mounts_below(key_of(p.guest));
    if (p.mount) {
        struct Pass { const std::function<void(const Entry&)>* entry; const std::vector<std::string>* mounted; } pass{&entry, &mounted};
        nue_vfs_list(p.host.c_str(), [](void* user, const nue_dir_entry* e) -> nue_bool {
            const Pass& to = *static_cast<const Pass*>(user);
            const std::string name = e->name;
            const auto hidden = [&](const std::string& mount) { return same_file(mount, name); };
            if (name.size() <= size_t(kMaxName) && std::none_of(to.mounted->begin(), to.mounted->end(), hidden)) {
                (*to.entry)({name, e->kind == NUE_ENTRY_DIRECTORY ? Kind::Directory : Kind::File});
            }
            return NUE_TRUE;
        }, &pass);
    }
    for (const std::string& name : mounted) entry({name, Kind::Directory});
    if (p.guest == "/") entry({"dev", Kind::Directory});
}

uint32_t inode_of(const std::string& guest) {
    if (guest == "/") return 2;                                          // as FreeBSD's root
    uint32_t h = 2166136261u;                                            // FNV-1a
    for (const char c : folded(guest)) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return h > 2 ? h : h + 3;
}

void fill(Stat& out, const Place& p, const Info& info) {
    out = Stat{};
    out.device = p.mount ? inode_of(p.mount->guest.empty() ? "/" : p.mount->guest) : 1;
    out.inode = inode_of(p.guest);
    out.links = 1;
    const bool may_write = writable(p);
    switch (info.kind) {
    case Kind::Directory:
        out.mode = uint16_t(kDirectoryKind | 0777);
        out.links = 2;
        out.size = out.block_size = 65536;
        out.blocks = 128;
        break;
    case Kind::Device:
        out.mode = uint16_t(kCharacterKind | 0666);
        out.special_device = out.inode;
        out.block_size = 4096;
        break;
    default:
        out.mode = uint16_t(kRegularKind | (!may_write ? 0555 : info.read_only ? 0444 : 0666));
        out.size = int64_t(info.size);
        out.blocks = blocks_for(info.size);
        out.block_size = may_write ? 32768 : 65536;
        break;
    }
    int64_t time = info.modified_ms * 1'000'000;
    if (info.kind != Kind::Device) time_of(p, time);
    int64_t seconds = time / 1'000'000'000, rest = time % 1'000'000'000;
    if (rest < 0) { rest += 1'000'000'000; --seconds; }
    out.accessed = out.modified = out.changed = out.created = {seconds, rest};
}

bool writable(const Place& p) { return p.mount && p.mount->writable; }

int32_t parent_for_new(const Place& p) {
    Info above;
    if (const int32_t error = look(place_of(parent_of(p.guest)), above)) return error;
    if (above.kind != Kind::Directory) return kENOTDIR;
    if (!writable(p)) return kEROFS;
    return p.impossible ? kEINVAL : 0;
}

}  // namespace nue::legacy::ps4::system::files
