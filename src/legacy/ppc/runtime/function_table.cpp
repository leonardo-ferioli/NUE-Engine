#include "nue_legacy/ppc/function_table.h"

namespace nue::legacy::ppc {

PPCFunctionTable::PPCFunctionTable(PPCAnyFunction miss) : pages_(new std::atomic<Slot*>[65536]), empty_(new Slot[kSlots]), miss_(miss) {
    for (uint32_t i = 0; i < kSlots; ++i) empty_[i].store(miss, std::memory_order_relaxed);
    for (uint32_t i = 0; i < 65536; ++i) pages_[i].store(empty_.get(), std::memory_order_relaxed);
}

PPCFunctionTable::~PPCFunctionTable() {
    for (uint32_t i = 0; i < 65536; ++i)
        if (Slot* page = pages_[i].load(std::memory_order_relaxed); page != empty_.get()) delete[] page;
}

void PPCFunctionTable::set(uint32_t address, PPCAnyFunction function) {
    std::atomic<Slot*>& entry = pages_[address >> 16];
    Slot* page = entry.load(std::memory_order_acquire);
    if (page == empty_.get()) {
        if (!function) return;
        std::lock_guard<std::mutex> lock(grow_);
        page = entry.load(std::memory_order_acquire);
        if (page == empty_.get()) {
            page = new Slot[kSlots];
            for (uint32_t i = 0; i < kSlots; ++i) page[i].store(miss_, std::memory_order_relaxed);
            entry.store(page, std::memory_order_release);           // pages live as long as the table: a reader may hold one
        }
    }
    page[(address & 0xFFFF) >> 2].store(function ? function : miss_, std::memory_order_release);
}

void PPCFunctionTable::clear(uint32_t first, uint32_t bytes) {
    for (uint64_t a = first & ~3u, end = uint64_t(first) + bytes; a < end;) {
        if (pages_[a >> 16].load(std::memory_order_acquire) == empty_.get()) { a = (a | 0xFFFF) + 1; continue; }
        clear(uint32_t(a));
        a += 4;
    }
}

}  // namespace nue::legacy::ppc
