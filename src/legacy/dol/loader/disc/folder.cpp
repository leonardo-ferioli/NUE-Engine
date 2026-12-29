// A disc that was taken apart into sys/ and files/. The offsets are the ones of the disc, so a game that has some of them built in finds its files; what a mod has made
// larger lies behind the end, and what changed its size has the new one in the table.
#include "disc/contents.hpp"
#include "disc/host_tree.hpp"
#include "disc/layout.hpp"
#include "nue/core.h"
#include "nue/storage.h"
#include "nue_legacy/dol/loader/executables.hpp"
#include "read.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace nue::legacy::dol {
namespace {
using namespace loader;

class Folder {
public:
    Folder(const std::string& root, unsigned shift) : root_(root), shift_(shift), disc_(std::make_unique<AssembledDisc>()) {}

    std::unique_ptr<Disc> open(std::string* error) {
        AssembledDisc& d = *disc_;
        if (!load("sys/boot.bin", d.boot_, error) || !load("sys/bi2.bin", d.bi2_, error) || !load("sys/main.dol", d.dol_, error)) return nullptr;
        if (d.boot_.size() < kBootBytes || d.bi2_.size() != kBi2Bytes)
            return give(error, "%s: sys/boot.bin has %zu bytes and sys/bi2.bin %zu; they have %u and %u on a disc", root_.c_str(), d.boot_.size(), d.bi2_.size(), kBootBytes, kBi2Bytes), nullptr;
        d.boot_.resize(kBootBytes);
        Dol dol;
        if (!parse_dol(d.dol_, dol, error)) return nullptr;
        nue_stat stat;
        NUE_STRUCT_INIT(&stat);
        loader_path_ = join(root_, "sys/apploader.img");
        loader_size_ = NUE_FAILED(nue_vfs_stat(loader_path_.c_str(), &stat)) || stat.kind != NUE_ENTRY_FILE ? 0 : stat.size;
        tree_ = list_tree(join(root_, "files"));
        if (!(nue_vfs_exists(join(root_, "sys/fst.bin").c_str()) ? take_table(error) : make_table(error))) return nullptr;

        d.contents.add(0, d.boot_);
        d.contents.add(kBi2Offset, d.bi2_);
        d.contents.add(header_.dol_offset, d.dol_);
        d.contents.add(header_.fst_offset, d.fst_);
        if (loader_size_) d.contents.add(kLoaderOffset, loader_size_, loader_path_);
        for (size_t n = 1; n < table_.size(); ++n)
            if (!table_[n].directory && table_[n].size) d.contents.add(table_[n].offset, table_[n].size, paths_[n]);
        d.contents.grow(shift_ ? kWiiDisc : kGameCubeDisc);
        return std::move(disc_);
    }

private:
    bool load(const char* name, std::vector<uint8_t>& to, std::string* error) { return load_file(join(root_, name), to, error); }
    std::string path_of(const HostEntry& e, uint32_t folder) const { return join(tree_.folders[folder].path, e.name); }
    uint64_t farthest() const { return uint64_t(shift_ ? 4 : 1) << 32; }            // what an offset of the table can say
    void put(uint32_t at, uint64_t value) { ppc::to_be<uint32_t>(disc_->boot_.data() + at, uint32_t(value >> shift_)); }

    // How much there is from an offset to the next thing on the disc.
    uint64_t room(uint64_t offset) const {
        uint64_t next = farthest();
        const auto look = [&](uint64_t other) { if (other > offset) next = std::min(next, other); };
        look(header_.dol_offset);
        look(header_.fst_offset);
        for (const FstEntry& e : table_) if (!e.directory && e.size) look(e.offset);
        return next - offset;
    }

    // The disc's own table, brought up to date with the files.
    bool take_table(std::string* error) {
        AssembledDisc& d = *disc_;
        if (!load("sys/fst.bin", d.fst_, error) || !parse_disc_header(d.boot_, header_, error) || !fits(error) || !parse_fst(d.fst_, shift_, table_, error)) return false;
        const uint64_t dol_room = room(header_.dol_offset);
        if (d.fst_.size() != header_.fst_size) {                                    // somebody made another one; the game asks boot.bin how large it is
            if (d.fst_.size() % 4 || d.fst_.size() > std::min<uint64_t>(room(header_.fst_offset), kLargestTable))
                return give(error, "%s: sys/fst.bin has %zu bytes, and there is no room for them. Without it a table is made", root_.c_str(), d.fst_.size());
            put(kFstSize, d.fst_.size());
            put(kFstLargest, std::max<uint64_t>(d.fst_.size(), header_.fst_max_size));
        }
        const std::vector<const HostEntry*> host = match(table_, tree_);
        paths_.resize(table_.size());
        std::vector<uint32_t> folder_of(table_.size());
        uint64_t end = align_up(std::max<uint64_t>(uint64_t(header_.fst_offset) + d.fst_.size(), header_.dol_offset + uint64_t(d.dol_.size())), kFileAlignment);
        for (const FstEntry& e : table_) if (!e.directory && e.size) end = std::max(end, align_up(e.offset + e.size, kFileAlignment));

        uint32_t missing = 0, moved = 0;
        std::string first;
        const auto place = [&](uint64_t size) {                                     // behind everything else
            const uint64_t at = end;
            end = align_up(end + size, kFileAlignment);
            ++moved;
            return at;
        };
        for (uint32_t n = 1; n < table_.size(); ++n) {
            FstEntry& e = table_[n];
            const HostEntry* const h = host[n];
            if (e.directory) {
                if (h) folder_of[n] = uint32_t(h->folder);
                continue;
            }
            if (!h) {
                if (e.size && missing++ == 0) first = e.name;
                continue;
            }
            paths_[n] = path_of(*h, folder_of[e.parent]);
            if (h->size == e.size) continue;
            if (h->size > 0xFFFFFFFF) return give(error, "%s: %llu bytes are more than the table can say", paths_[n].c_str(), static_cast<unsigned long long>(h->size));
            if (h->size > e.size) e.offset = place(h->size);
            e.size = uint32_t(h->size);
            if (e.offset + e.size > farthest()) return give(error, "%s: there is no room for it on the disc any more", paths_[n].c_str());
            ppc::to_be<uint32_t>(d.fst_.data() + size_t(n) * 12 + 4, uint32_t(e.offset >> shift_));
            ppc::to_be<uint32_t>(d.fst_.data() + size_t(n) * 12 + 8, e.size);
        }
        if (d.dol_.size() > dol_room) {
            const uint64_t at = place(d.dol_.size());
            if (at + d.dol_.size() > 0xFFFFFFFF) return give(error, "%s: sys/main.dol has grown, and there is no room for it on the disc any more", root_.c_str());
            header_.dol_offset = uint32_t(at);
            put(kDolOffset, at);
        }
        if (missing) nue_log_write(NUE_LOG_WARN, "dol_loader", nullptr, 0, "%s: %u files of the disc's table are not in files/, %s among them; reading them fails", root_.c_str(), missing, first.c_str());
        if (moved) nue_log_write(NUE_LOG_INFO, "dol_loader", nullptr, 0, "%s: %u files are larger than on the disc and lie behind it now", root_.c_str(), moved);
        const size_t more = unclaimed();
        if (more) nue_log_write(NUE_LOG_WARN, "dol_loader", nullptr, 0, "%s: %zu files are not in the disc's table, and the game will not find them. Without sys/fst.bin a table with them is made",
                                root_.c_str(), more);
        return true;
    }

    // One for the files there are, as the tools that build discs do it: in the order of the names, without regard to case.
    bool make_table(std::string* error) {
        AssembledDisc& d = *disc_;
        table_.push_back({true, "", 0, 0, 0, 0});
        paths_.emplace_back();
        struct Open { uint32_t folder, entry; size_t next; };
        std::vector<Open> open = {{0, 0, 0}};
        while (!open.empty()) {
            const uint32_t folder = open.back().folder, entry = open.back().entry;
            const std::vector<HostEntry>& held = tree_.folders[folder].entries;
            if (open.back().next == held.size()) {
                table_[entry].next = uint32_t(table_.size());
                open.pop_back();
                continue;
            }
            const HostEntry& h = held[open.back().next++];
            const uint32_t number = uint32_t(table_.size());
            if (h.size > 0xFFFFFFFF) return give(error, "%s: %llu bytes are more than a table can say", path_of(h, folder).c_str(), static_cast<unsigned long long>(h.size));
            table_.push_back({h.folder >= 0, h.name, 0, uint32_t(h.size), entry, number + 1});
            paths_.push_back(h.folder >= 0 ? std::string() : path_of(h, folder));
            if (h.folder >= 0) open.push_back({uint32_t(h.folder), number, 0});
        }

        const uint64_t dol = align_up(kLoaderOffset + loader_size_, 0x100), table = align_up(dol + d.dol_.size(), 0x100), size = write_fst(table_, shift_).size();
        uint64_t end = align_up(table + size, kFileAlignment);
        for (size_t n = 1; n < table_.size(); ++n) {
            FstEntry& e = table_[n];
            if (e.directory) continue;
            e.offset = end;
            end = align_up(end + e.size, kFileAlignment);
        }
        if (end > farthest()) return give(error, "%s: %llu bytes are more than the table of a disc can say", root_.c_str(), static_cast<unsigned long long>(end));
        d.fst_ = write_fst(table_, shift_);
        put(kDolOffset, dol);
        put(kFstOffset, table);
        put(kFstSize, size);
        put(kFstLargest, size);
        return parse_disc_header(d.boot_, header_, error) && fits(error);
    }

    bool fits(std::string* error) const {
        if (header_.wii == (shift_ == 2)) return true;
        return give(error, "%s: this is a disc of the %s", root_.c_str(), header_.wii ? "Wii" : "GameCube");
    }
    size_t unclaimed() const {
        size_t n = 0;
        for (const HostFolder& f : tree_.folders)
            for (const HostEntry& h : f.entries) n += h.folder < 0 && !h.claimed;
        return n;
    }

    std::string root_, loader_path_;
    unsigned shift_;
    uint64_t loader_size_ = 0;
    std::unique_ptr<AssembledDisc> disc_;
    HostTree tree_;
    DiscHeader header_;
    std::vector<FstEntry> table_;
    std::vector<std::string> paths_;                                                // of each entry the file of the host; "" when there is none
};
}  // namespace

std::unique_ptr<Disc> open_folder(const std::string& root, unsigned offset_shift, std::string* error) {
    if (offset_shift != 0 && offset_shift != 2) return give(error, "%s: offsets divided by %u; a GameCube's are whole (0), and a Wii's divided by 4 (2)", root.c_str(), 1u << (offset_shift & 31)), nullptr;
    return Folder(root, offset_shift).open(error);
}

}  // namespace nue::legacy::dol
