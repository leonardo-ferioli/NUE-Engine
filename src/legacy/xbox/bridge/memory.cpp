#include "nue_legacy/xbox/bridge/memory.hpp"

#include <bit>
#include <iterator>

namespace nue::legacy::xbox {
namespace {
// Of the marks of a place
constexpr uint32_t kProtectionBits = 0x07FF;
constexpr uint32_t kBacked = 0x4000;                    // no page, but the host still has memory there
constexpr uint32_t kReserved = 0x2000;                  // system region: the guard of the pages above it: no page, and not free
constexpr uint32_t kLast = 0x8000;                      // system region: the end of an allocation

constexpr uint32_t kInstancePages = 16;
constexpr uint32_t kKeep = 64;                          // pages: a shorter run leaves its memory to whoever comes there next
constexpr uint32_t kSystemPages = (kSystemEnd - kSystemBegin) / kPage;

uint32_t folded(uint32_t address) { return address - kWriteCombined < kWriteCombinedSize ? address - kWriteCombined + kRamBegin : address; }
uint32_t page_of(uint32_t address) { return address & ~(kPage - 1); }
uint32_t pages_of(uint64_t bytes) { return uint32_t((bytes + kPage - 1) / kPage); }
}  // namespace

std::unique_ptr<Memory> Memory::create(uint32_t ram_bytes, std::string* error) {
    const auto fail = [&](const char* why) { if (error) *error = why; return std::unique_ptr<Memory>(); };
    if (ram_bytes < (1u << 20) || ram_bytes > kRamDebug || ram_bytes % (1u << 20)) return fail("xbox: RAM is 1 to 128 MiB");
    std::unique_ptr<Memory> m(new Memory);
    ArenaConfig config;
    config.alloc_begin = config.alloc_end = kSystemEnd;             // its own allocator is not used: it knows nothing of pages of RAM
    m->arena_ = ArenaMemory::create(config);
    if (!m->arena_) return fail("xbox: this machine does not reserve 4 GiB of address space");
    if (NUE_FAILED(m->arena_->commit(kRamBegin, ram_bytes, kPageReadWrite))) return fail("xbox: no memory for the console's RAM");
    m->base_ = m->arena_->base();
    m->physical_ = PhysicalMemory(m->base_ + kRamBegin, ram_bytes);

    const uint32_t pages = ram_bytes / kPage;
    m->ram_.resize(pages);
    m->free_.assign(pages / 64, ~uint64_t(0));
    m->counts_[size_t(PageUse::Free)] = pages;
    m->user_.resize(kUserEnd / kPage);
    m->system_.resize(kSystemPages);
    m->holes_[0] = kSystemPages;

    // The first page is the game's (its pushbuffer begins with a jump there); it is never given out, so that no allocation has the physical address 0. At the top are 4 bytes
    // for each page of RAM, and below them the instance memory.
    m->instance_end_ = pages - std::max(pages / (kPage / 4), 1u);
    m->instance_begin_ = m->contiguous_end_ = m->instance_end_ - kInstancePages;
    const Page kernel{.protection = kPageReadWrite, .use = PageUse::Kernel};
    m->become(0, kernel);
    m->become((kKernelImage - kRamBegin) / kPage, kernel);
    for (uint32_t page = m->instance_begin_; page < pages; ++page) m->become(page, kernel);
    return m;
}

// ---------------------------------------------------------------------------------------------------- pages of RAM
// Every change of a page's use goes through here.
void Memory::become(uint32_t page, const Page& next) {
    Page& p = ram_[page];
    --counts_[size_t(p.use)];
    ++counts_[size_t(next.use)];
    const uint64_t bit = uint64_t(1) << page % 64;
    if (next.use == PageUse::Free) {
        free_[page / 64] |= bit;
        lowest_ = std::min(lowest_, page / 64);
    } else {
        free_[page / 64] &= ~bit;
    }
    p = next;
    if (shown_) *ptr<uint32_t>(shown_) = free_pages();
}
void Memory::release(uint32_t page) {
    become(page, {});
    physical_.set_page(page, base_ + kRamBegin + size_t(page) * kPage);
}
// There must be one. Pages for the other regions come from the bottom, because what lies in a row is given from the top.
uint32_t Memory::lowest_free() {
    while (!free_[lowest_]) ++lowest_;
    return lowest_ * 64 + uint32_t(std::countr_zero(free_[lowest_]));
}
// Gives pages of RAM to `count` addresses of the user or the system region that have none. Zeroed.
bool Memory::back(uint32_t address, uint32_t count, uint32_t protection, PageUse use) {
    Place* const places = place(address);
    uint32_t backed = 0;
    for (uint32_t n = 0; n < count; ++n) backed += (places[n].bits & kBacked) != 0;
    if (backed < count && NUE_FAILED(arena_->commit(address, count * kPage, kPageReadWrite))) return false;
    for (uint32_t n = 0; n < count; ++n) {
        uint8_t* const host = base_ + address + size_t(n) * kPage;
        if (places[n].bits & kBacked) std::memset(host, 0, kPage);
        const uint32_t page = lowest_free();
        become(page, {.owner = address + n * kPage, .use = use});
        places[n] = {uint16_t(page + 1), uint16_t(protection & kProtectionBits)};
        physical_.set_page(page, host);
    }
    backed_ -= backed;
    return true;
}
// `count` addresses in a row have lost their pages. Asking the host for every single page costs more than clearing one, and it keeps a list of the pieces that grows with
// each hole. So short runs stay with this class, as many pages as the console has at most, and only long ones go back.
void Memory::vacate(uint32_t address, uint32_t count) {
    const bool keep = count < kKeep && backed_ + count <= ram_.size();
    if (keep) backed_ += count;
    else arena_->decommit(address, count * kPage);
    Place* const places = place(address);
    for (uint32_t n = 0; n < count; ++n) places[n] = {0, uint16_t(keep ? kBacked : 0)};
}

Memory::Place* Memory::place(uint32_t address) {
    if (address < kUserEnd) return &user_[address / kPage];
    if (address - kSystemBegin < kSystemEnd - kSystemBegin) return &system_[(address - kSystemBegin) / kPage];
    return nullptr;
}
const Memory::Page* Memory::page_at(uint32_t address) const {
    address = folded(address);
    if (address - kRamBegin < ram_bytes()) {
        const Page& p = ram_[(address - kRamBegin) / kPage];
        return p.use == PageUse::Free || p.owner ? nullptr : &p;
    }
    const Place* p = place(address);
    return p && p->page ? &ram_[p->page - 1] : nullptr;
}

// ---------------------------------------------------------------------------------------------------- any region
bool Memory::mapped(uint32_t address, uint32_t bytes) const {
    address = folded(address);
    const uint64_t end = uint64_t(address) + std::max(bytes, 1u);
    if (address - kRamBegin < ram_bytes()) return end <= uint64_t(kRamBegin) + ram_bytes();
    for (uint64_t at = page_of(address); at < end; at += kPage) {
        const Place* p = at < kSystemEnd ? place(uint32_t(at)) : nullptr;
        if (!p || !p->page) return false;
    }
    return true;
}
PageUse Memory::use(uint32_t address) const {
    const Page* p = page_at(address);
    return p ? p->use : PageUse::Free;
}
uint32_t Memory::protection(uint32_t address) const {
    const Page* p = page_at(address);
    return !p ? 0 : p->owner ? place(address)->bits & kProtectionBits : p->protection;
}
void Memory::protect(uint32_t address, uint32_t bytes, uint32_t protection) {
    address = folded(address);
    const uint64_t end = std::min(uint64_t(address) + bytes, uint64_t(1) << 32);
    for (uint64_t at = page_of(address); at < end; at += kPage) {
        const uint32_t here = uint32_t(at);
        if (!page_at(here)) continue;
        if (Place* p = place(here)) p->bits = uint16_t((p->bits & ~kProtectionBits) | (protection & kProtectionBits));
        else ram_[(here - kRamBegin) / kPage].protection = uint16_t(protection & kProtectionBits);
    }
}

// ---------------------------------------------------------------------------------------------------- the user region
bool Memory::map(uint32_t address, uint32_t bytes, uint32_t protection, PageUse use) {
    const uint32_t first = address / kPage, count = bytes / kPage;
    if (address % kPage || bytes % kPage || address < kUserBegin || uint64_t(address) + bytes > kUserEnd || count > free_pages()) return false;
    for (uint32_t n = 0; n < count; ++n) if (user_[first + n].page) return false;
    return count == 0 || back(address, count, protection, use);
}
void Memory::unmap(uint32_t address, uint32_t bytes) {
    const uint32_t end = uint32_t(std::min<uint64_t>(pages_of(uint64_t(address) + bytes), user_.size()));
    uint32_t run = 0;
    for (uint32_t n = address / kPage; n <= end; ++n) {
        if (n < end && user_[n].page) {
            release(user_[n].page - 1u);
            ++run;
        } else if (run) {
            vacate((n - run) * kPage, run);
            run = 0;
        }
    }
}
void Memory::set_use(uint32_t address, uint32_t bytes, PageUse use) {
    const uint32_t end = uint32_t(std::min<uint64_t>(pages_of(uint64_t(address) + bytes), user_.size()));
    for (uint32_t n = address / kPage; n < end; ++n) {
        if (!user_[n].page) continue;
        Page p = ram_[user_[n].page - 1u];
        p.use = use;
        become(user_[n].page - 1u, p);
    }
}

// ---------------------------------------------------------------------------------------------------- RAM in one piece
uint32_t Memory::allocate_contiguous(uint32_t bytes, uint32_t lowest, uint32_t highest, uint32_t alignment, uint32_t protection) {
    const uint32_t count = pages_of(bytes), step = std::max(alignment / kPage, 1u);
    if (!count || count > free_pages() || (step & (step - 1))) return 0;
    const uint32_t end = std::min(highest / kPage + 1, contiguous_end_), begin = std::max(std::min(lowest / kPage, end - 1), 1u);
    // From the top down. A page in the way sends the search below it, so that every page is looked at once.
    const auto search = [&](bool move) -> uint32_t {
        for (uint32_t top = end; top >= begin + count;) {
            const uint32_t page = (top - count) / step * step;
            if (page < begin) break;
            uint32_t n = count;
            while (n && (is_free(page + n - 1) || (move && can_move(page + n - 1)))) --n;
            if (!n) return page;
            top = page + n - 1;
        }
        return 0;
    };
    uint32_t page = search(false);
    if (!page) page = search(true);
    if (!page) return 0;
    take_run(page, count, protection);
    const uint32_t address = kRamBegin + page * kPage;
    std::memset(base_ + address, 0, size_t(count) * kPage);
    return address;
}
// The pages of the run that belong to another region are given other numbers. Their bytes stay where the host has them, so there is nothing to copy; the count is enough,
// because the run is not longer than all the pages that are free.
void Memory::take_run(uint32_t first, uint32_t count, uint32_t protection) {
    const Page taken{.protection = uint16_t(protection & kProtectionBits), .use = PageUse::Contiguous};
    std::vector<uint32_t> busy;
    for (uint32_t page = first; page < first + count; ++page) {
        if (is_free(page)) become(page, taken);
        else busy.push_back(page);
    }
    for (const uint32_t page : busy) {
        const Page moved = ram_[page];
        const uint32_t to = lowest_free();
        become(to, moved);
        place(moved.owner)->page = uint16_t(to + 1);
        physical_.set_page(to, base_ + moved.owner);
        become(page, taken);
        physical_.set_page(page, base_ + kRamBegin + size_t(page) * kPage);
    }
    ram_[first + count - 1].last = true;
}
uint32_t Memory::free_contiguous(uint32_t address) {
    const uint32_t count = contiguous_size(address) / kPage, first = (folded(address) - kRamBegin) / kPage;
    if (!count) return 0;
    for (uint32_t n = 0; n < count; ++n) release(first + n);
    if (ram_[first - 1].use == PageUse::Contiguous) ram_[first - 1].last = true;        // page 0 is the kernel's: there is always one before
    return count;
}
uint32_t Memory::contiguous_size(uint32_t address) const {
    address = folded(address);
    if (address - kRamBegin >= ram_bytes()) return 0;
    const uint32_t first = (address - kRamBegin) / kPage;
    uint32_t page = first;
    while (page < ram_.size() && ram_[page].use == PageUse::Contiguous) if (ram_[page++].last) break;
    return (page - first) * kPage;
}
void Memory::persist(uint32_t address, uint32_t bytes, bool keep) {
    address = folded(address);
    for (uint64_t at = page_of(address); at < uint64_t(address) + bytes; at += kPage) {
        if (at - kRamBegin >= ram_bytes()) continue;
        Page& p = ram_[(at - kRamBegin) / kPage];
        if (p.use == PageUse::Contiguous) p.kept = keep;
    }
}
bool Memory::persists(uint32_t address) const {
    const Page* p = page_at(address);
    return p && p->kept;
}
std::vector<Memory::Piece> Memory::persistent() const {
    std::vector<Piece> pieces;
    for (uint32_t page = 1; page < contiguous_end_; ++page) {
        const Page& p = ram_[page];
        if (!p.kept) continue;
        const uint32_t address = kRamBegin + page * kPage;
        if (pieces.empty() || pieces.back().ends || pieces.back().protection != p.protection) pieces.push_back({address, p.protection, false, {}});
        Piece& piece = pieces.back();
        piece.bytes.insert(piece.bytes.end(), base_ + address, base_ + address + kPage);
        piece.ends = p.last || !ram_[page + 1].kept;
    }
    return pieces;
}
bool Memory::restore(const std::vector<Piece>& pieces) {
    bool all = true;
    for (const Piece& piece : pieces) {
        const uint32_t first = (piece.address - kRamBegin) / kPage, count = pages_of(piece.bytes.size());
        bool good = piece.address > kRamBegin && piece.address % kPage == 0 && count && count <= free_pages() && first < contiguous_end_ && count <= contiguous_end_ - first;
        for (uint32_t n = 0; good && n < count; ++n) good = is_free(first + n) || can_move(first + n);
        all &= good;
        if (!good) continue;
        take_run(first, count, piece.protection);
        std::memcpy(base_ + piece.address, piece.bytes.data(), piece.bytes.size());
        for (uint32_t n = 0; n < count; ++n) ram_[first + n].kept = true;
        ram_[first + count - 1].last = piece.ends;
    }
    return all;
}
uint32_t Memory::claim_instance_memory(uint32_t bytes) {
    if (bytes != 0xFFFFFFFF) {
        const uint32_t stays = std::min(pages_of(bytes), instance_end_ - instance_begin_);
        for (; instance_begin_ < instance_end_ - stays; ++instance_begin_) release(instance_begin_);
    }
    return kRamBegin + instance_end_ * kPage;
}

// ---------------------------------------------------------------------------------------------------- the system region, by pages
uint32_t Memory::allocate_pages(uint32_t bytes, PageUse use, uint32_t protection, uint32_t alignment, bool guard) {
    const uint32_t count = pages_of(bytes), below = guard ? 1 : 0, step = std::max(alignment / kPage, 1u);
    if (!count || count > free_pages()) return 0;
    for (auto h = holes_.begin(); h != holes_.end(); ++h) {
        const uint32_t begin = h->first, end = begin + h->second, at = (begin + below + step - 1) / step * step;
        if (at + count > end) continue;
        const uint32_t address = kSystemBegin + at * kPage;
        if (!back(address, count, protection, use)) return 0;
        system_[at + count - 1].bits |= kLast;
        if (guard) system_[at - 1].bits |= kReserved;
        holes_.erase(h);
        if (at - below > begin) holes_[begin] = at - below - begin;
        if (end > at + count) holes_[at + count] = end - at - count;
        return address;
    }
    return 0;
}
uint32_t Memory::release_pages(uint32_t address, uint32_t bytes) {
    if (address - kSystemBegin >= kSystemEnd - kSystemBegin || small_.count(page_of(address))) return 0;
    const uint32_t first = (address - kSystemBegin) / kPage, most = bytes ? pages_of(uint64_t(address % kPage) + bytes) : kSystemPages;
    uint32_t count = 0;
    for (bool last = false; !last && count < most && first + count < kSystemPages && system_[first + count].page; ++count) {
        last = system_[first + count].bits & kLast;
        release(system_[first + count].page - 1u);
    }
    if (!count) return 0;
    vacate(page_of(address), count);
    uint32_t begin = first;
    if (first && system_[first - 1].page) {
        system_[first - 1].bits |= kLast;                           // what stays of the allocation ends here now
    } else if (first && system_[first - 1].bits & kReserved) {
        system_[first - 1].bits &= ~kReserved;                      // the guard goes with its pages
        --begin;
    }
    add_hole(begin, first + count - begin);
    return count;
}
void Memory::add_hole(uint32_t first, uint32_t count) {
    auto next = holes_.lower_bound(first);
    if (next != holes_.end() && next->first == first + count) {
        count += next->second;
        next = holes_.erase(next);
    }
    if (next != holes_.begin()) {
        const auto before = std::prev(next);
        if (before->first + before->second == first) {
            before->second += count;
            return;
        }
    }
    holes_[first] = count;
}

// ---------------------------------------------------------------------------------------------------- the system region, by blocks
uint32_t Memory::allocate_system(uint32_t bytes, uint32_t alignment) {
    alignment = std::max(alignment, 16u);
    if (alignment & (alignment - 1)) return 0;
    if (alignment >= kPage) return allocate_pages(std::max(bytes, 1u), PageUse::Stack, kPageReadWrite, alignment);
    if (bytes > kPage - alignment) return allocate_pages(bytes, PageUse::Pool);
    return allocate_small(bytes, alignment);
}
// Blocks begin on 16 bytes. The 8 bytes before each belong to it, as on the console, where the pool's header is there; what counts is kept on the host, where a title that
// writes past the end of a block does not reach it.
uint32_t Memory::allocate_small(uint32_t bytes, uint32_t alignment) {
    const uint32_t units = std::max((bytes + 7) / 8, 1u), need = units / 2 + 1, step = alignment / 16;
    const auto place_in = [&](Small& s) -> uint32_t {               // 0: it does not fit
        uint32_t room = 0;
        for (uint32_t from = 1; from <= 256;) {
            uint32_t to = from;
            while (to < 256 && !s.size[to]) ++to;
            const uint32_t end = to < 256 ? to : 257;               // the last block has no header of a next one to leave room for
            const uint32_t at = (from + step - 1) / step * step;
            if (at + need <= end && at * 16 + units * 8 <= kPage) return at;
            room = std::max(room, end - from);
            if (to >= 256) break;
            from = to + s.size[to] / 2 + 1;
        }
        s.room = room;
        return 0;
    };
    const auto put = [&](uint32_t page, Small& s, uint32_t at) {
        s.size[at] = uint16_t(units);
        ++s.blocks;
        std::memset(base_ + page + at * 16 - 8, 0, units * 8 + 8);
        return page + at * 16;
    };
    for (auto& [page, s] : small_) {
        if (s.room < need) continue;
        if (const uint32_t at = place_in(s)) return put(page, s, at);
    }
    const uint32_t page = allocate_pages(kPage, PageUse::Pool);
    if (!page) return 0;
    Small& s = small_[page];
    return put(page, s, step);                                      // allocate_system() lets nothing through that would not fit there
}
bool Memory::free_system(uint32_t address) {
    if (address % kPage == 0) return release_pages(address) != 0;
    const auto page = small_.find(page_of(address));
    const uint32_t at = address % kPage / 16;
    if (address % 16 || page == small_.end() || !page->second.size[at]) return false;
    page->second.size[at] = 0;
    page->second.room = 256;
    if (--page->second.blocks == 0) {
        small_.erase(page);
        release_pages(page_of(address));
    }
    return true;
}
uint32_t Memory::system_size(uint32_t address) const {
    if (address - kSystemBegin >= kSystemEnd - kSystemBegin) return 0;
    if (const auto page = small_.find(page_of(address)); page != small_.end()) return address % 16 ? 0 : page->second.size[address % kPage / 16] * 8u;
    const uint32_t first = (address - kSystemBegin) / kPage;
    uint32_t n = first;
    while (n < kSystemPages && system_[n].page) if (system_[n++].bits & kLast) break;
    return (n - first) * kPage;
}

// ---------------------------------------------------------------------------------------------------- physical addresses
uint32_t Memory::physical_address(uint32_t address) const {
    address = folded(address);
    if (address - kRamBegin < ram_bytes()) return address - kRamBegin;
    const Place* p = place(address);
    return p && p->page ? (p->page - 1u) * kPage + address % kPage : 0xFFFFFFFF;
}
uint32_t Memory::guest_address(uint32_t physical) const {
    if (physical >= ram_bytes()) return 0;
    const uint32_t owner = ram_[physical / kPage].owner;
    return owner ? owner + physical % kPage : kRamBegin + physical;
}
void Memory::lock(uint32_t physical, bool locked) {
    if (physical >= ram_bytes()) return;
    Page& p = ram_[physical / kPage];
    if (locked && p.use != PageUse::Free && p.locks < 0xFFFF) ++p.locks;
    if (!locked && p.locks) --p.locks;
}
uint32_t Memory::locks(uint32_t physical) const { return physical < ram_bytes() ? ram_[physical / kPage].locks : 0; }
void Memory::show_free_pages(uint32_t address) {
    shown_ = address;
    if (shown_) *ptr<uint32_t>(shown_) = free_pages();
}

}  // namespace nue::legacy::xbox
