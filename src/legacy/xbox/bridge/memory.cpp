#include "nue_legacy/xbox/bridge/memory.hpp"

namespace nue::legacy::xbox {

std::unique_ptr<Memory> Memory::create(uint32_t ram_bytes, std::string* error) {
    const auto fail = [&](const char* why) { if (error) *error = why; return std::unique_ptr<Memory>(); };
    if (ram_bytes < (1u << 20) || ram_bytes > kRamDebug || ram_bytes % (1u << 20)) return fail("xbox: RAM is 1 to 128 MiB");
    std::unique_ptr<Memory> m(new Memory);
    ArenaConfig config;
    config.alloc_begin = kSystemBegin;
    config.alloc_end = kSystemEnd;
    m->arena_ = ArenaMemory::create(config);
    if (!m->arena_) return fail("xbox: this machine does not reserve 4 GiB of address space");
    if (NUE_FAILED(m->arena_->commit(kRamBegin, ram_bytes, kPageReadWrite))) return fail("xbox: no memory for the console's RAM");
    m->base_ = m->arena_->base();
    m->physical_ = PhysicalMemory(m->base_ + kRamBegin, ram_bytes);
    m->ram_.resize(ram_bytes / kPage);
    m->user_.resize(kUserEnd / kPage);
    m->free_pages_ = uint32_t(m->ram_.size());
    // The first page is the game's (its pushbuffer begins with a jump there); it is never given out, so that no allocation has the physical address 0.
    m->ram_[0] = {Use::Contiguous, kPageReadWrite, 1};
    --m->free_pages_;
    return m;
}

bool Memory::map(uint32_t address, uint32_t bytes, uint32_t protection) {
    const uint32_t first = address / kPage, count = bytes / kPage;
    if (address % kPage || bytes % kPage || address < kUserBegin || uint64_t(address) + bytes > kUserEnd || count > free_pages_) return false;
    for (uint32_t n = 0; n < count; ++n) if (user_[first + n]) return false;
    if (NUE_FAILED(arena_->commit(address, bytes, protection))) return false;
    uint32_t page = 0;                                              // from the bottom: what lies in a row is given from the top
    for (uint32_t n = 0; n < count; ++n) {
        while (ram_[page].use != Use::Free) ++page;
        ram_[page] = {Use::User, protection, 0};
        user_[first + n] = page + 1;
        physical_.set_page(page, base_ + address + size_t(n) * kPage);
    }
    free_pages_ -= count;
    return true;
}
void Memory::unmap(uint32_t address, uint32_t bytes) {
    for (uint32_t n = address / kPage; n < user_.size() && uint64_t(n) * kPage < uint64_t(address) + bytes; ++n) {
        if (!user_[n]) continue;
        const uint32_t page = user_[n] - 1;
        user_[n] = 0;
        ram_[page] = {};
        physical_.set_page(page, base_ + kRamBegin + size_t(page) * kPage);
        arena_->decommit(n * kPage, kPage);
        ++free_pages_;
    }
}
bool Memory::mapped(uint32_t address, uint32_t bytes) const {
    if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
    return arena_->host(address, bytes) != nullptr;
}
uint32_t Memory::protection(uint32_t address) const {
    if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
    if (address - kRamBegin < ram_bytes()) return ram_[(address - kRamBegin) / kPage].protection;
    return arena_->protection(address);
}
void Memory::protect(uint32_t address, uint32_t bytes, uint32_t protection) {
    for (uint64_t at = address & ~(kPage - 1); at < uint64_t(address) + bytes; at += kPage) {
        if (at - kRamBegin < ram_bytes()) ram_[(at - kRamBegin) / kPage].protection = protection;
        else arena_->protect(uint32_t(at), kPage, protection);
    }
}

uint32_t Memory::allocate_contiguous(uint32_t bytes, uint32_t lowest, uint32_t highest, uint32_t alignment, uint32_t protection) {
    if (bytes == 0 || bytes > ram_bytes() || (alignment & (alignment - 1))) return 0;
    const uint32_t count = (bytes + kPage - 1) / kPage, step = std::max(alignment / kPage, 1u);
    if (count > free_pages_) return 0;
    const uint32_t end = uint32_t(std::min<uint64_t>(ram_.size(), (uint64_t(highest) + 1) / kPage));
    if (end < count) return 0;
    for (int64_t page = (end - count) / step * step; page >= int64_t(lowest / kPage); page -= step) {
        uint32_t n = 0;
        while (n < count && ram_[size_t(page) + n].use == Use::Free) ++n;
        if (n < count) continue;
        for (n = 0; n < count; ++n) ram_[size_t(page) + n] = {Use::Contiguous, protection, n ? 0 : count};
        free_pages_ -= count;
        const uint32_t address = kRamBegin + uint32_t(page) * kPage;
        std::memset(base_ + address, 0, size_t(count) * kPage);
        return address;
    }
    return 0;
}
void Memory::free_contiguous(uint32_t address) {
    if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
    const uint32_t count = contiguous_size(address) / kPage, page = (address - kRamBegin) / kPage;
    if (page == 0) return;
    for (uint32_t n = 0; n < count; ++n) ram_[page + n] = {};
    free_pages_ += count;
}
uint32_t Memory::contiguous_size(uint32_t address) const {
    if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
    if (address - kRamBegin >= ram_bytes()) return 0;
    const Page& p = ram_[(address - kRamBegin) / kPage];
    return p.use == Use::Contiguous ? p.size * kPage : 0;
}

uint32_t Memory::physical_address(uint32_t address) const {
    if (address - kWriteCombined < kWriteCombinedSize) address = address - kWriteCombined + kRamBegin;
    if (address - kRamBegin < ram_bytes()) return address - kRamBegin;
    if (address / kPage < user_.size() && user_[address / kPage]) return (user_[address / kPage] - 1) * kPage + address % kPage;
    return 0xFFFFFFFF;
}

}  // namespace nue::legacy::xbox
