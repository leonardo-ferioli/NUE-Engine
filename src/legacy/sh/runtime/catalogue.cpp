#include "nue_legacy/sh/catalogue.hpp"

namespace nue::legacy::sh {

void CodeCatalogue::add(const CodeModule& module) {
    for (uint32_t i = 0; i < module.section_count; ++i) {
        const CodeSection& s = module.sections[i];
        known_.push_back(&s);
        if (s.resident) table_.add(s);
    }
}

bool CodeCatalogue::present(const CodeSection& s) const {
    const uint8_t* bytes = memory_(s.address, s.size);
    return bytes && code_hash(bytes, s.size, s.checked, s.checked_count, kHeadBytes) == s.head && code_hash(bytes, s.size, s.checked, s.checked_count) == s.hash;
}

unsigned CodeCatalogue::changed(uint32_t address, uint32_t bytes) {
    unsigned registered = 0;
    const uint32_t mask = table_.mask();
    const auto touched = [&](const CodeSection& s) { return !s.resident && (((s.address - address) & mask) < bytes || ((address - s.address) & mask) < s.size); };
    // First everything that is gone, then what came: a program that leaves takes its whole range out of the table.
    for (const CodeSection* s : known_) if (touched(*s) && table_.holds(*s) && !present(*s)) table_.remove(s->address, s->size);
    for (const CodeSection* s : known_) if (touched(*s) && !table_.holds(*s) && present(*s)) { table_.add(*s); ++registered; }
    return registered;
}

bool CodeCatalogue::arrive(uint32_t address) {
    for (const CodeSection* s : known_) {
        if (((address - s->address) & table_.mask()) >= s->size || table_.holds(*s) || !present(*s)) continue;
        table_.add(*s);
        return true;
    }
    return false;
}

}  // namespace nue::legacy::sh
