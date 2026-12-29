// NtQueryDirectoryFile: what is in a directory, one entry for each call. The mask of the first call holds for the ones after it, and so does what was there at that moment. FATX and the
// disc's file system have no "." and "..".
#include "io/files.hpp"
#include "io/marks.hpp"
#include "io/requests.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint64_t kListTime = 300'000;                             // of a stepped clock

struct Collector { Kernel& k; Volume& v; const std::string& directory; const std::string& mask; std::vector<Entry>& to; };
nue_bool NUE_CALL collect(void* userdata, const nue_dir_entry* e) {
    const Collector& c = *static_cast<Collector*>(userdata);
    if (e->kind != NUE_ENTRY_FILE && e->kind != NUE_ENTRY_DIRECTORY) return NUE_TRUE;
    std::string name;
    if (!console_name(c.v, e->name, name)) {
        c.k.log_once("xbox: the console cannot have a file with the name " + std::string(e->name) + ", so the title does not see it");
        return NUE_TRUE;
    }
    if (!matches(name, c.mask)) return NUE_TRUE;
    const bool directory = e->kind == NUE_ENTRY_DIRECTORY;
    const int64_t date = console_date(e->modified_unix_ms);
    Entry entry{name, directory, directory ? 0 : e->size, date, date, date, c.v.kind == Volume::Kind::Disc ? uint32_t(kReadOnly) : 0u};
    const std::string path = (c.directory == "\\" ? std::string() : c.directory) + '\\' + name;
    if (const auto open = c.v.nodes.find(Objects::key(path)); open != c.v.nodes.end()) {    // it knows better than the host, which may not have been told yet
        if (const std::shared_ptr<Node> n = open->second.lock()) {
            entry = {name, n->directory, n->size, n->creation, n->access, n->write, n->attributes};
            c.to.push_back(entry);
            return NUE_TRUE;
        }
    }
    if (const Mark* const m = mark_of(c.v, path, directory, e->modified_unix_ms)) {
        entry.attributes = m->attributes;
        entry.creation = m->creation;
        entry.access = m->access;
        entry.write = m->write;
    }
    c.to.push_back(std::move(entry));
    return NUE_TRUE;
}

// How the classes differ: what stands in front of the name.
uint32_t head_of(uint32_t what) { return what == kFileDirectory ? uint32_t(sizeof(DirectoryInformation)) : what == kFileNames ? uint32_t(sizeof(NamesInformation)) : 0; }

NtStatus NtQueryDirectoryFile(X86Context& ctx, uint32_t handle, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint32_t buffer, uint32_t bytes, uint32_t what,
                              Guest<AnsiString> mask, uint8_t restart) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t head = head_of(what);
    if (!head) return kStatusInvalidInfoClass;
    if (bytes < head + 4) return kStatusInfoLengthMismatch;
    std::shared_ptr<Request> r;
    if (const NtStatus status = begin(k, handle, event, apc, context, status_block, 0, r); status != kStatusSuccess) return status;
    OpenFile& o = *r->open;
    const Node& n = *r->node;
    if (!n.directory) return answer(*r, kStatusInvalidParameter, 0);
    if (!there(k, {{buffer, bytes}})) return answer(*r, kStatusAccessViolation, 0);
    const bool first = !o.listing;
    if (first || restart) {
        if (first || mask) o.mask = std::string(k.text(mask.address));      // a new one only when it begins anew
        o.listing = true;
        o.next = 0;
        o.entries.clear();
        Collector c{k, *n.volume, n.path, o.mask, o.entries};
        nue_vfs_list(host_path(*n.volume, n.path).c_str(), collect, &c);
    }
    if (o.next >= o.entries.size()) return answer(*r, o.entries.empty() && (first || restart) ? kStatusNoSuchFile : kStatusNoMoreFiles, 0);

    const Entry& e = o.entries[o.next++];
    const uint32_t length = uint32_t(e.name.size()), fits = std::min(length, bytes - head);
    if (what == kFileNames) *k.ptr<NamesInformation>(buffer) = {0, uint32_t(o.next), length};
    else {
        const uint32_t attributes = e.attributes | (e.directory ? kDirectory : 0u);
        *k.ptr<DirectoryInformation>(buffer) = {0, uint32_t(o.next), e.creation, e.access, e.write, e.write, int64_t(e.size), int64_t(clusters(e.size) * kCluster), attributes ? attributes : uint32_t(kNormal), length};
    }
    std::memcpy(k.ptr<char>(buffer + head), e.name.data(), fits);
    const NtStatus status = fits < length ? kStatusBufferOverflow : kStatusSuccess;
    if (r->synchronous) return answer(*r, status, head + fits);
    r->status = status;
    r->information = head + fits;
    return later(r, kListTime);
}
}  // namespace

void add_listing(Exports& e) { NUE_XBOX_EXPORT(e, NtQueryDirectoryFile); }

}  // namespace nue::legacy::xbox::system::io
