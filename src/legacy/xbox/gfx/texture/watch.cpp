#include "texture/watch.hpp"

#include <algorithm>

namespace nue::legacy::xbox::gfx::tex {

void ChipWrites::add(uint32_t physical, uint32_t bytes) {
    if (!bytes) return;
    physical &= 0x07FFFFFF;
    if (!seen_ && physical == last_ && bytes == last_bytes_) return;    // the same target, drawn to again before anybody looked
    seen_ = false;
    last_ = physical;
    last_bytes_ = bytes;
    ++clock_;
    const uint64_t end = std::min<uint64_t>((uint64_t(physical) + bytes + kPage - 1) / kPage, pages_.size());
    for (uint64_t n = physical / kPage; n < end; ++n) pages_[size_t(n)] = clock_;
}

void Watch::start(const PhysicalMemory& ram, const ChipWrites& chip, uint32_t physical, uint32_t bytes, uint64_t frame) {
    physical_ = physical & 0x07FFFFFF;
    bytes_ = bytes;
    pages_.assign(bytes ? (physical_ % kPage + size_t(bytes) + kPage - 1) / kPage : 0, Page{});
    clock_ = chip.now();
    start_ = looked_ = frame;
    ever_changed_ = any_ = false;
    turn_ = 0;
    for (uint32_t n = 0; n < pages_.size(); ++n) { compare(ram, n, 0, kPageParts); pages_[n].changed = false; }
    any_ = false;
    compared_ = 0;
}

void Watch::compare(const PhysicalMemory& ram, uint32_t n, uint32_t first_part, uint32_t parts) {
    const uint32_t first = page_begin(n), end = page_end(n);
    // Every page is asked for by itself: they need not lie in one piece, and the program may have moved one since.
    const uint8_t* const host = ram.at((physical_ / kPage + n) * kPage, kPage);
    if (!host) return;
    Page& page = pages_[n];
    for (uint32_t part = first_part; part < first_part + parts; ++part) {
        const uint64_t number = hash_part(host, part % kPageParts, first, end);
        uint64_t& known = page.part[part % kPageParts];
        if (number != known) { known = number; page.changed = any_ = true; }
    }
    compared_ += uint64_t(end - first) * parts / kPageParts;
}

bool Watch::look(const PhysicalMemory& ram, const ChipWrites& chip, uint64_t frame) {
    if (any_) for (Page& p : pages_) p.changed = false;
    any_ = false;
    const uint64_t since = clock_, now = chip.now();
    const bool first = frame != looked_, paused = frame > looked_ + 1, little = bytes_ <= kSmall;
    const bool moving = ever_changed_ && frame - changed_at_ < kLively, fresh = frame - start_ < kLively;
    clock_ = now;
    looked_ = frame;

    // The first time in a frame: in full, or its turn. Later in the same frame only what changed a moment ago is worth a look: a picture that the processor draws.
    const bool all = first ? little || moving || fresh || paused : moving && little;
    const bool turn = first || moving;
    if (!all && !turn && since == now) return false;
    for (uint32_t n = 0; n < pages_.size(); ++n) {
        if (all || chip.latest(physical_ / kPage + n) > since) compare(ram, n, 0, kPageParts);
        else if (turn) compare(ram, n, turn_, 1);
        if (any_ && !all) break;
    }
    if (turn && !all) turn_ = (turn_ + 1) % kPageParts;
    // One difference: the rest of it may have changed too, and half a new picture must not be shown.
    if (any_ && !all) for (uint32_t n = 0; n < pages_.size(); ++n) compare(ram, n, 0, kPageParts);
    if (any_) { ever_changed_ = true; changed_at_ = frame; }
    return any_;
}

bool Watch::changed(uint32_t at, uint32_t bytes) const {
    if (!any_ || !bytes) return false;
    const uint32_t offset = physical_ % kPage, first = (offset + at) / kPage, last = (offset + at + bytes - 1) / kPage;
    for (uint32_t n = first; n <= last && n < pages_.size(); ++n) if (pages_[n].changed) return true;
    return false;
}

}  // namespace nue::legacy::xbox::gfx::tex
