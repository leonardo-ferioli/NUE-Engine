#include "code_watch.hpp"

#include "nue/core.h"
#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <utility>

namespace nue::legacy::dreamcast::bridge {

CodeWatch::CodeWatch(sh::FunctionTable& functions, sh::CodeCatalogue& catalogue, machine::Clock& clock, sh::CodeCatalogue::Memory memory)
    : interval(kClock / 60), functions_(functions), catalogue_(catalogue), clock_(clock), memory_(std::move(memory)), later_([this](uint64_t) { look(); }) {}
CodeWatch::~CodeWatch() { clock_.cancel(later_); }

bool CodeWatch::touches(const sh::CodeSection& s, uint32_t address, uint32_t bytes) const {
    const uint32_t mask = functions_.mask();
    return ((s.address - address) & mask) < bytes || ((address - s.address) & mask) < s.size;
}
bool CodeWatch::starts_the_same(const sh::CodeSection& s) const {
    const uint8_t* bytes = memory_(s.address, s.size);
    return bytes && sh::code_hash(bytes, s.size, s.checked, s.checked_count, sh::kHeadBytes) == s.head;
}

void CodeWatch::arrived(uint32_t address, uint32_t bytes) {
    if (const unsigned sections = catalogue_.changed(address, bytes))
        nue_log_write(NUE_LOG_DEBUG, "dreamcast.bridge", nullptr, 0, "%u sections of the program came into memory between %08X and %08X", sections, unsigned(address), unsigned(address + bytes));
}

void CodeWatch::written_back(uint32_t address) {
    if (scattered_) return;
    const uint32_t line = address & ~31u;
    if (!written_.empty()) {
        Range& last = written_.back();
        if (line == last.end) { last.end += 32; return; }
        if (line >= last.begin && line < last.end) return;
    }
    if (written_.size() >= most_ranges) { written_.clear(); scattered_ = true; return; }
    written_.push_back({line, line + 32});
}

// Line after line of a range: each only takes its section out of the table. The next call into the section finds nothing, and its bytes are looked at then, once for all of its lines.
void CodeWatch::emptied(uint32_t address) {
    std::vector<const sh::CodeSection*> gone;
    for (const sh::CodeSection* s : functions_.placed()) if (!s->resident && touches(*s, address & ~31u, 32)) gone.push_back(s);
    for (const sh::CodeSection* s : gone) functions_.remove(s->address, s->size);
}

void CodeWatch::emptied() {
    std::vector<Range> written;
    written.swap(written_);
    scattered_ = false;
    if (!looked_ || clock_.now() - when_ >= interval) return look();
    // Not again so soon. What the program named is looked at, and what is registered is looked at a little: the first bytes of another program are others. The rest is owed.
    for (const Range& r : written) arrived(r.begin, r.end - r.begin);
    const std::vector<const sh::CodeSection*> placed = functions_.placed();
    for (const sh::CodeSection* s : placed) if (!s->resident && functions_.holds(*s) && !starts_the_same(*s)) arrived(s->address, s->size);
    if (!later_.armed()) clock_.at(later_, when_ + interval);
}

void CodeWatch::look() {
    clock_.cancel(later_);
    looked_ = true;
    when_ = clock_.now();
    arrived(kRam, kRamBytes);
}

}  // namespace nue::legacy::dreamcast::bridge
