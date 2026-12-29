// The window over nue/vm.h, for a host that cannot show the same memory twice. Physical memory is then made of the pages where it is mapped: while a range is at one address it
// cannot be at another, and what it held when it was unmapped waits in a copy, except pages of zeros. Another thread that touches a page while something is mapped over it sees
// it gone for a moment, as nothing here can replace memory in one step.
#include "memory/host.hpp"

#include "nue/vm.h"

#include <cstring>
#include <iterator>
#include <map>
#include <unordered_map>

namespace nue::legacy::ps4::memory {
namespace {

constexpr uint64_t kStep = 4ull << 20;                                  // so much is copied before its pages go
const uint8_t kZeros[kPage] = {};

uint32_t vm_access(Access a) { return a == Access::ReadWrite ? uint32_t(NUE_VM_READ | NUE_VM_WRITE) : a == Access::Read ? uint32_t(NUE_VM_READ) : 0; }

class RegionMemory final : public HostMemory {
public:
    ~RegionMemory() override { for (const auto& [address, piece] : pieces_) nue_vm_release(piece.region); }
    bool aliases() const override { return false; }
    uint64_t grain() const override {
        nue_vm_info info{};
        info.struct_size = sizeof info;
        nue_vm_get_info(&info);
        return std::max<uint64_t>(info.granularity, kPage);
    }
    bool add_piece(uint64_t address, uint64_t size) override {
        nue_vm_reserve_desc desc{};
        desc.struct_size = sizeof desc;
        desc.size = size;
        desc.preferred = reinterpret_cast<const void*>(static_cast<uintptr_t>(address));
        desc.flags = NUE_VM_RESERVE_EXACT;
        Piece piece{0, size};
        if (nue_vm_reserve(&desc, &piece.region, nullptr) != NUE_OK) return false;
        pieces_[address] = piece;
        return true;
    }

    bool commit(uint64_t address, uint64_t size, Access access) override {
        if (each(address, size, [&](nue_vm_region r, uint64_t offset, uint64_t n) { return nue_vm_commit(r, offset, n, vm_access(access)) == NUE_OK; })) return true;
        drop(address, size);
        return false;
    }
    bool can_show(uint64_t address, uint64_t size, uint64_t offset) const override {
        for (const auto& [at, view] : views_) {
            // the part of it that the new mapping replaces does not count
            const uint64_t end = address + size, view_end = at + view.size;
            const uint64_t before = at < address ? std::min(view.size, address - at) : 0, after = view_end > end ? std::min(view.size, view_end - end) : 0;
            if (before && view.offset < offset + size && offset < view.offset + before) return false;
            const uint64_t tail = view.offset + view.size - after;
            if (after && tail < offset + size && offset < tail + after) return false;
        }
        return true;
    }
    bool map(uint64_t address, uint64_t size, uint64_t offset, Access access) override {
        if (!clear(address, size) || !commit(address, size, Access::ReadWrite)) return false;
        for (uint64_t done = 0; done < size; done += kPage) {
            const auto kept = kept_.find((offset + done) / kPage);
            if (kept == kept_.end()) continue;
            std::memcpy(reinterpret_cast<void*>(address + done), kept->second.get(), kPage);
            kept_.erase(kept);
        }
        views_[address] = {size, offset};
        if (access != Access::ReadWrite && !protect(address, size, access)) { clear(address, size); return false; }
        return true;
    }
    bool protect(uint64_t address, uint64_t size, Access access) override {
        return each(address, size, [&](nue_vm_region r, uint64_t offset, uint64_t n) { return nue_vm_protect(r, offset, n, vm_access(access)) == NUE_OK; });
    }
    bool clear(uint64_t address, uint64_t size) override {
        cut(address);
        cut(address + size);
        for (auto it = views_.lower_bound(address); it != views_.end() && it->first < address + size; it = views_.erase(it)) {
            for (uint64_t done = 0; done < it->second.size; done += kStep) {
                const uint64_t n = std::min(kStep, it->second.size - done);
                keep(it->first + done, n, it->second.offset + done);
                drop(it->first + done, n);
            }
        }
        return drop(address, size);
    }

private:
    struct Piece { nue_vm_region region = 0; uint64_t size = 0; };
    struct View { uint64_t size = 0, offset = 0; };

    template <typename F> bool each(uint64_t address, uint64_t size, F&& f) {          // the parts of a range that are in different pieces
        for (const uint64_t end = address + size; address < end;) {
            const auto next = pieces_.upper_bound(address);
            if (next == pieces_.begin()) return false;
            const auto& [base, piece] = *std::prev(next);
            if (address >= base + piece.size) return false;
            const uint64_t stop = std::min(end, base + piece.size);
            if (!f(piece.region, address - base, stop - address)) return false;
            address = stop;
        }
        return true;
    }
    bool drop(uint64_t address, uint64_t size) { return each(address, size, [](nue_vm_region r, uint64_t offset, uint64_t n) { return nue_vm_decommit(r, offset, n) == NUE_OK; }); }
    void cut(uint64_t at) {
        auto it = views_.lower_bound(at);
        if (it == views_.begin()) return;
        --it;
        if (it->first + it->second.size <= at) return;
        const uint64_t left = at - it->first;
        views_[at] = {it->second.size - left, it->second.offset + left};
        it->second.size = left;
    }
    void keep(uint64_t address, uint64_t size, uint64_t offset) {
        protect(address, size, Access::Read);
        for (uint64_t done = 0; done < size; done += kPage) {
            const void* page = reinterpret_cast<const void*>(address + done);
            if (!std::memcmp(page, kZeros, kPage)) continue;
            auto copy = std::make_unique<uint8_t[]>(kPage);
            std::memcpy(copy.get(), page, kPage);
            kept_[(offset + done) / kPage] = std::move(copy);
        }
    }

    std::map<uint64_t, Piece> pieces_;
    std::map<uint64_t, View> views_;                                    // by address; none shows what another one does
    std::unordered_map<uint64_t, std::unique_ptr<uint8_t[]>> kept_;     // by page of physical memory
};

}  // namespace

std::unique_ptr<HostMemory> make_region_memory() { return std::make_unique<RegionMemory>(); }

}  // namespace nue::legacy::ps4::memory
