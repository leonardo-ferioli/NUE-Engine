#include "analyse/analyser.hpp"

#include <algorithm>
#include <iterator>

namespace nue::legacy::mips::recomp::analyser {

Analyser::Analyser(const Program& program, const Config& config, Problems& problems)
    : program_(program), config_(config), problems_(problems), image_(program, config), found_(image_.code.size()), named_(image_.code.size()), touched_(image_.code.size()), names_(config.functions) {}

void Analyser::seed() {
    for (const KnownFunction& k : config_.functions) {
        const std::vector<unsigned> homes = image_.holders(k.address);
        if (homes.empty()) problems_.add(k.address, "the configuration names a function here, and no code section has an instruction at this address");
        else if (image_.excluded(k.address)) problems_.add(k.address, "the configuration names a function here, inside a range that it calls data");
        else if (homes.size() == 1) start(homes[0], k.address, k.size);
        else for (unsigned c : homes) exact_.push_back({c, k.address, 0});            // overlays: the list does not say which of them it means, so each has to agree
    }
    for (const ProgramSymbol& s : program_.symbols) {
        if (s.kind == SymbolKind::data || s.name.empty()) continue;
        const ProgramSymbol*& named = symbols_[{s.section, s.offset}];
        if (!named || (s.kind == SymbolKind::function && named->kind != SymbolKind::function)) named = &s;
    }
    for (const ProgramSymbol& s : program_.symbols) {
        const int c = image_.code_of(s.section);
        if (c < 0) continue;
        const uint32_t address = program_.sections[s.section].address + s.offset;
        if (s.kind == SymbolKind::function) start(unsigned(c), address, s.size);
        else if (s.kind == SymbolKind::unknown) exact_.push_back({unsigned(c), address, 0});
        else for (uint32_t at = 0; at < std::max(s.size, 1u) && image_.code[unsigned(c)].has(address + at); at += 4) touched_[unsigned(c)].insert(address + at);
    }
    if (program_.entry) {
        const std::vector<unsigned> homes = image_.holders(program_.entry);
        if (homes.empty()) problems_.add(program_.entry, "the program's entry point is not in a code section");
        else start(homes[0], program_.entry);
    }
    for (const ProgramRelocation& r : program_.relocations) {
        const int c = image_.code_of(r.target_section);
        uint32_t word = 0;
        if (c < 0 || !image_.word(r.section, program_.sections[r.section].address + r.offset, &word)) continue;
        const uint32_t address = program_.sections[r.target_section].address + r.target_offset;
        const unsigned op = word >> 26;
        switch (r.type) {
        case RelocationType::jump26: if (op == 0x03) start(unsigned(c), address); break;                       // jal. A `j` stays inside its function as often as not
        case RelocationType::low16: if (op != 0x09 && op != 0x0D && op != 0x19) break; [[fallthrough]];        // addiu, ori, daddiu: the address itself, and not what is there
        case RelocationType::abs32:
            exact_.push_back({unsigned(c), address, 0});
            named_[unsigned(c)].insert(address);
            break;
        default: break;
        }
    }
    std::sort(exact_.begin(), exact_.end(), [](const Place& a, const Place& b) { return a.code != b.code ? a.code < b.code : a.address < b.address; });

    uint32_t lowest = ~0u, highest = 0;
    for (const Code& code : image_.code) { lowest = std::min(lowest, code.begin); highest = std::max(highest, code.end); }
    for (uint32_t n = 0; n < program_.sections.size(); ++n) {
        const ProgramSection& s = program_.sections[n];
        uint32_t value = 0;
        for (uint32_t at = (s.address + 3) & ~3u; image_.word(n, at, &value); at += 4) {
            if (value < lowest || value >= highest || (value & 3) || image_.holders(value).empty()) continue;
            words_.push_back({n, at, value});
        }
    }
}

void Analyser::start(unsigned c, uint32_t address, uint32_t size) {
    if (!image_.code[c].has(address) || image_.imported(address) || image_.excluded(address)) return;
    Functions& functions = found_[c];
    const auto [it, fresh] = functions.try_emplace(address);
    Found& f = it->second;
    if (!fresh && f.certain && (f.size || !size)) return;
    f.certain = true;
    ++changes_;
    if (!f.size) f.size = size;
    queue_.insert({c, address});
    // A function that went over this address ends here from now on.
    for (auto before = it; before != functions.begin();) {
        --before;
        if (queue_.count({c, before->first})) continue;
        if (before->second.end > address) queue_.insert({c, before->first});
        break;
    }
}

void Analyser::reach(unsigned c, const Walk::Transfer& t) {
    if (t.section >= 0) {
        const int to = image_.code_of(uint32_t(t.section));
        if (to >= 0) start(unsigned(to), t.target);
        return;
    }
    const std::vector<unsigned> to = homes(c, t.target);
    if (to.size() == 1) start(to[0], t.target);
    else for (unsigned h : to) perhaps_.insert({h, t.target});
}

void Analyser::suggest(unsigned c, const Walk::Transfer& t) {
    std::vector<unsigned> to = homes(c, t.target);
    if (t.section >= 0) { to.clear(); if (const int known = image_.code_of(uint32_t(t.section)); known >= 0) to.push_back(unsigned(known)); }
    if (to.size() != 1 || !image_.code[to[0]].has(t.target) || image_.imported(t.target) || image_.excluded(t.target) || containing(to[0], t.target) != found_[to[0]].end()) return;
    found_[to[0]][t.target].source = Source::jump;
    queue_.insert({to[0], t.target});
}

bool Analyser::confirm() {
    const size_t before = changes_;
    for (unsigned c = 0; c < found_.size(); ++c) {
        std::vector<uint32_t> guesses;
        for (const auto& [address, f] : found_[c]) if (!f.certain) guesses.push_back(address);
        for (uint32_t address : guesses) start(c, address);
    }
    close();
    return changes_ != before;
}

std::vector<unsigned> Analyser::homes(unsigned c, uint32_t address) const {
    if (image_.code[c].has(address)) return {c};
    return image_.holders(address);
}

void Analyser::close() {
    while (!queue_.empty()) {
        const auto [c, address] = *queue_.begin();
        queue_.erase(queue_.begin());
        visit(c, address);
    }
}

Extent Analyser::extent(unsigned c, uint32_t address, uint32_t size) const {
    const Code& code = image_.code[c];
    Extent e;
    e.begin = address;
    e.limit = code.end;
    e.sized = size != 0;
    size = (size + 3) & ~3u;
    auto next = found_[c].upper_bound(address);
    while (next != found_[c].end() && !next->second.certain) ++next;
    if (next != found_[c].end()) e.limit = next->first;
    if (size && size < e.limit - address) {
        e.limit = address + size;
        const Instruction& last = code.at(e.limit - 4);
        if (last.valid && last.transfers()) e.limit += 4;                  // a size that leaves out the last delay slot
    }
    return e;
}

Walk Analyser::look(unsigned c, const Extent& e) const {
    const Functions& functions = found_[c];
    return walk(image_, image_.code[c], e, [&](uint32_t a) {
        const auto it = functions.find(a);
        return it != functions.end() && (it->second.certain || it->second.source <= Source::pair);
    });
}

// What a function shows about the data around it.
void Analyser::remember(unsigned c, const Walk& w) {
    for (const Table& t : w.read) {
        uint32_t& end = tables_[{t.section, t.address}];
        end = std::max(end, t.end());
    }
    for (uint32_t address : w.touched) {
        const std::vector<unsigned> where = homes(c, address);
        if (where.size() == 1) touched_[where[0]].insert(address);
    }
}

void Analyser::visit(unsigned c, uint32_t address) {
    Functions& functions = found_[c];
    const auto it = functions.find(address);
    if (it == functions.end()) return;
    Found& f = it->second;
    Extent e = extent(c, address, f.size);
    e.landings = f.landings;
    f.walk = look(c, e);
    f.end = e.sized ? e.limit : f.walk.end;
    if (!f.certain && !passes(c, f.walk, f.source)) { functions.erase(it); return; }
    remember(c, f.walk);

    // Guesses that it goes over. Where it jumps to is a part of it; what it only runs into, or passes by, is a function that something has the address of. A guess leaves that open: it will be asked again.
    for (auto other = std::next(it); other != functions.end() && other->first < f.end;) {
        const uint32_t there = other->first;
        if (!f.certain || f.size || (f.walk.mark(there) & kJoined)) {
            queue_.erase({c, there});
            other = functions.erase(other);
        } else {
            ++other;
            start(c, there);
        }
    }
    for (const Walk::Transfer& t : f.walk.calls) reach(c, t);
    for (const Walk::Transfer& t : f.walk.leaves) if (f.certain) reach(c, t); else suggest(c, t);
}

// The function whose extent has this address; the end of the map when none has.
Analyser::Functions::iterator Analyser::containing(unsigned c, uint32_t address) {
    Functions& functions = found_[c];
    auto it = functions.upper_bound(address);
    if (it == functions.begin()) return functions.end();
    --it;
    return address < it->second.end || address == it->first ? it : functions.end();
}

}  // namespace nue::legacy::mips::recomp::analyser
