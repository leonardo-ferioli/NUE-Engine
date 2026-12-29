// Which recompiled code is in memory. The program's own is there from the start. What a game loads later goes to addresses that other code had before, and nothing announces it but the flush of the instruction
// cache, the end of a transfer, or a call to an address that has no function. So the bytes decide: a section is in memory when their hash is the one that the recompiler wrote down, and a function is there as long
// as its own bytes are what they were when its section was found.
#include "nue_legacy/ps1/bridge/machine.hpp"

#include "nue_legacy/mips/endian.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace nue::legacy::ps1 {

namespace {
bool touch(uint32_t a, uint32_t a_bytes, uint32_t b, uint32_t b_bytes) { return a - b < b_bytes || b - a < a_bytes; }

void check(const mips::CodeModule<Context>& module) {
    if (module.version != mips::kCodeModuleVersion) mips::fatal("ps1: the code of %s was written by another version of nue_mips_recomp (%u; this is %u): recompile it", module.name, module.version, mips::kCodeModuleVersion);
    if (module.profile != mips::Profile::r3000a) mips::fatal("ps1: the code of %s is for another processor: its program needs the profile r3000a", module.name);
    if (!module.checked_returns) nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "%s was recompiled without checked_returns: a longjmp, a thread or the way back from an exception that leaves its functions loses the program", module.name);
}

bool all_zero(const uint8_t* bytes, uint32_t size) { return std::all_of(bytes, bytes + size, [](uint8_t b) { return b == 0; }); }
}  // namespace

bool Machine::holds(const Section& s) const {
    const uint8_t* bytes = memory_->host(Memory::fold(s.address), s.size);
    return bytes && s.size && mips::code_hash(bytes, s.size, s.relocated, s.relocated_count) == s.hash;
}

// The section was registered just now: writes down its functions as they are in memory. The sections that had a part of its place are not whole any more.
void Machine::remember(const Section& s) {
    const uint32_t at = Memory::fold(s.address);
    std::erase_if(seen_, [&](const Seen& k) { return k.section == &s; });
    for (Seen& k : seen_) if (touch(Memory::fold(k.section->address), k.section->size, at, s.size)) k.whole = false;
    Seen fresh{&s, {}, true};
    fresh.functions.reserve(s.entry_count);
    for (uint32_t i = 0; i < s.entry_count; ++i) fresh.functions.push_back(mips::code_hash(base() + at + s.entries[i].offset, s.entries[i].size));
    seen_.push_back(std::move(fresh));
}

void Machine::add_code(const mips::CodeModule<Context>& module) {
    check(module);
    for (uint32_t i = 0; i < module.section_count; ++i) {
        const Section& s = module.sections[i];
        functions_.add(s, s.address);
        if (holds(s)) remember(s);
        else if (const uint8_t* bytes = memory(Memory::fold(s.address), s.size); !bytes || !all_zero(bytes, s.size))         // zeros: it is loaded later
            nue_log_write(NUE_LOG_WARN, "ps1.bridge", nullptr, 0, "what is in memory at %08X is not what %s was recompiled from: another version of the program, or it has run already", s.address, s.name);
    }
    functions_.add_imports(module);
}

void Machine::add_overlays(const mips::CodeModule<Context>& module) {
    check(module);
    if (std::find(overlays_.begin(), overlays_.end(), &module) == overlays_.end()) overlays_.push_back(&module);
    for (uint32_t i = 0; i < module.section_count; ++i) recognise(module.sections[i]);
}

// Registers an overlay if its bytes are in memory; true also when it is registered already.
bool Machine::recognise(const Section& s) {
    for (const Seen& k : seen_) {
        if (k.section != &s || !k.whole) continue;                                  // whole: its code is what it was; that its data has changed since does not matter
        const auto& placed = functions_.placed();
        if (std::none_of(placed.begin(), placed.end(), [&](const auto& p) { return p.section == &s; })) functions_.add(s, s.address);       // somebody took it out of the table
        return true;
    }
    if (!holds(s)) return false;
    functions_.add(s, s.address);
    remember(s);
    nue_log_write(NUE_LOG_DEBUG, "ps1.bridge", nullptr, 0, "%s is at %08X now", s.name, s.address);
    return true;
}

// The range was written. A function in it whose bytes are different now is not there any more.
void Machine::forget_changed(uint32_t begin, uint32_t bytes) {
    for (Seen& k : seen_) {
        const Section& s = *k.section;
        const uint32_t at = Memory::fold(s.address);
        if (!touch(at, s.size, begin, bytes)) continue;
        uint32_t gone = 0;
        for (uint32_t i = 0; i < s.entry_count; ++i) {
            const mips::CodeEntry<Context>& e = s.entries[i];
            if (!touch(at + e.offset, e.size, begin, bytes) || mips::code_hash(base() + at + e.offset, e.size) == k.functions[i]) continue;
            k.whole = false;
            if (functions_.find(at + e.offset) != e.function) continue;            // another section's by now, or one that the project put there
            functions_.remove(s.address + e.offset, 4);
            ++gone;
        }
        if (gone) nue_log_write(NUE_LOG_DEBUG, "ps1.bridge", nullptr, 0, "%s: %u functions were written over between %08X and %08X", s.name, gone, begin, begin + bytes);
    }
    std::erase_if(seen_, [&](const Seen& k) {                                       // nothing is left of it
        return !k.whole && std::none_of(functions_.placed().begin(), functions_.placed().end(), [&](const auto& p) { return p.section == k.section; });
    });
}

bool Machine::code_written(uint32_t physical, uint32_t bytes) {
    const uint32_t begin = Memory::fold(physical);
    if (!bytes) return false;
    forget_changed(begin, bytes);
    // Code that was registered before its bytes were there (add_code, then a kernel that loads the program): now its functions can be written down.
    std::vector<const Section*> late;
    for (const auto& p : functions_.placed())
        if (touch(Memory::fold(p.address), p.section->size, begin, bytes) && std::none_of(seen_.begin(), seen_.end(), [&](const Seen& k) { return k.section == p.section; })) late.push_back(p.section);
    for (const Section* s : late) if (Memory::fold(s->address) - begin < bytes && Memory::fold(s->address) + s->size - 1 - begin < bytes && holds(*s)) remember(*s);

    bool found = false;
    for (const mips::CodeModule<Context>* module : overlays_) {
        for (uint32_t i = 0; i < module->section_count; ++i) {
            const Section& s = module->sections[i];
            const uint32_t first = Memory::fold(s.address), last = first + s.size - 1;
            if (s.size && (first - begin < bytes || last - begin < bytes)) found |= recognise(s);
        }
    }
    return found;
}

// ---------------------------------------------------------------------------------------------------- a call or a jump to an address where no function begins
void Machine::missing(Context& ctx, uint8_t* base) {
    if (functions_.enter(ctx, base)) return;
    // Loaded, and nobody flushed the cache: that works on the console when nothing else had the same lines of it.
    const uint32_t at = Memory::fold(ctx.pc);
    for (size_t m = 0; m < overlays_.size(); ++m) {
        for (uint32_t i = 0; i < overlays_[m]->section_count; ++i) {
            const Section& s = overlays_[m]->sections[i];
            if (at - Memory::fold(s.address) >= s.size) continue;
            forget_changed(Memory::fold(s.address), s.size);
            if (recognise(s) && functions_.enter(ctx, base)) return;
        }
    }
    stop(ctx);
}

void Machine::stop(const Context& ctx) const {
    const uint32_t at = Memory::fold(ctx.pc);
    char line[200];
    std::string why;
    const uint8_t* bytes = at & 3 ? nullptr : memory_->host(at, 16);
    if (at & 3) {
        why = "that is no address of an instruction";
    } else if (at == 0xA0 || at == 0xB0 || at == 0xC0) {
        std::snprintf(line, sizeof line, "function %02X of the kernel's table %c, and nothing answers there", mips::lo32(ctx.r[9]) & 0xFF, char('A' + ((at - 0xA0) >> 4)));
        why = line;
    } else if (!bytes) {
        why = "no memory is there";
    } else if (all_zero(bytes, 16)) {
        why = "memory holds zeros there: nothing was loaded, or it was cleared";
    } else {
        for (const auto& p : functions_.placed()) {
            if (at - Memory::fold(p.address) >= p.section->size) continue;
            const bool whole = std::any_of(seen_.begin(), seen_.end(), [&](const Seen& k) { return k.section == p.section && k.whole; });
            std::snprintf(line, sizeof line, whole ? "it is in %.60s, which was recompiled, and no function or label of it: name it in the configuration" : "%.60s was there, and other bytes were written over parts of it since", p.section->name);
            why = line;
        }
        if (why.empty()) {
            uint32_t w[4];
            for (unsigned i = 0; i < 4; ++i) w[i] = mips::load_guest<uint32_t, false>(bytes + 4 * i);
            std::snprintf(line, sizeof line, "code that arrived later and was not recompiled; it begins with the words %08X %08X %08X %08X", w[0], w[1], w[2], w[3]);
            why = line;
        }
    }
    std::string known;
    for (const mips::CodeModule<Context>* module : overlays_) {
        for (uint32_t i = 0; i < module->section_count; ++i) {
            const Section& s = module->sections[i];
            if (at - Memory::fold(s.address) < s.size && known.size() < 300) known += std::string(known.empty() ? "" : ", ") + s.name;
        }
    }
    if (!known.empty()) known = ". Overlays for this place, none of which has the bytes that are there: " + known;
    mips::fatal("ps1: call to %08X (ra %08X), where there is no recompiled code: %s%s", ctx.pc, mips::lo32(ctx.r[31]), why.c_str(), known.c_str());
}

}  // namespace nue::legacy::ps1
