// What is left between the functions when nobody mentions it any more, and the result of it all.
#include "analyse/analyser.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::mips::recomp::analyser {

// Functions that nothing in the program refers to, as far as can be seen: they may be reached through an address that is computed. A piece of code between two functions that holds together counts as one.
bool Analyser::gaps() {
    bool any = false;
    for (unsigned c = 0; c < image_.code.size(); ++c) {
        const Code& code = image_.code[c];
        for (uint32_t at = code.begin; at < code.end;) {
            const auto in = containing(c, at);
            if (in != found_[c].end()) { at = std::max(at + 4, in->second.end); continue; }
            if (image_.imported(at)) {                                     // the stub, or the function that the host replaces
                const Walk w = look(c, extent(c, at, 0));
                at = std::max(at + 4, w.problems.empty() ? w.end : 0u);
                continue;
            }
            if (code.word(at) != 0 && begins(c, at) && consider(c, at, Source::gap)) { any = true; continue; }
            at += 4;
        }
    }
    return any;
}

// The configuration's name first, then the program's. In overlays a name of the configuration goes to the function of its size, and to one only.
std::string Analyser::name_of(unsigned c, uint32_t address, uint32_t size) {
    KnownFunction* best = nullptr;
    for (KnownFunction& k : names_) if (k.address == address && !k.name.empty() && (!best || (k.size == size && best->size != size))) best = &k;
    const bool shared = image_.holders(address).size() > 1;
    if (best && (!shared || !best->size || best->size == size)) return std::exchange(best->name, std::string());

    const uint32_t section = image_.code[c].section, offset = address - program_.sections[section].address;
    const ProgramSymbol* symbol = nullptr;
    for (const ProgramSymbol& s : program_.symbols) if (s.section == section && s.offset == offset && s.kind != SymbolKind::data && !s.name.empty()) {
        if (!symbol || (s.kind == SymbolKind::function && symbol->kind != SymbolKind::function)) symbol = &s;
    }
    return symbol ? symbol->name : std::string();
}

Analysis Analyser::finish() {
    // Addresses that the code has in its hands and that are in the middle of a function: a place to come back to, which somebody will jump to.
    std::vector<std::set<uint32_t>> taken = named_;
    for (unsigned c = 0; c < found_.size(); ++c) for (const auto& [address, f] : found_[c]) for (uint32_t a : f.walk.formed) for (unsigned h : homes(c, a)) taken[h].insert(a);
    // and, for functions with a jump that was not understood, what words in data say
    std::vector<std::set<uint32_t>> pointed(found_.size());
    for (const Word& w : words_) {
        const int c = image_.code_of(w.section);
        for (unsigned h : c >= 0 ? homes(unsigned(c), w.value) : image_.holders(w.value)) pointed[h].insert(w.value);
    }

    Analysis a;
    std::set<std::pair<uint32_t, std::string>> said;
    for (unsigned c = 0; c < found_.size(); ++c) for (const auto& entry : found_[c]) {
        const uint32_t address = entry.first;
        const Found& f = entry.second;
        for (const Problem& p : f.walk.problems) if (said.insert({p.address, p.text}).second) problems_.add(p.address, p.text);
        if (f.end <= address) continue;                                    // its first word is no instruction: a problem, and not a function
        GuestFunction g;
        g.section = image_.code[c].section;
        g.address = address;
        g.size = f.end - address;
        g.name = name_of(c, address, g.size);
        g.labels = f.walk.labels;
        g.tables = f.walk.tables;
        std::sort(g.tables.begin(), g.tables.end(), [](const JumpTable& x, const JumpTable& y) { return x.jump < y.jump; });
        g.pointer_jumps = f.walk.pointer_jumps;
        g.returns = f.walk.returns;
        g.leaves_by_pointer = !g.pointer_jumps.empty();
        const auto also = [&](const std::set<uint32_t>& list) {
            for (auto it = list.upper_bound(address); it != list.end() && *it < f.end; ++it) if (f.walk.mark(*it) & kReached) g.labels.insert(*it);
        };
        also(taken[c]);
        if (g.leaves_by_pointer) also(pointed[c]);
        for (uint32_t at = address; at < f.end; at += 4) {
            if (f.walk.mark(at) & (kReached | kSlot)) continue;
            if (!g.unreached.empty() && g.unreached.back().address + g.unreached.back().size == at) g.unreached.back().size += 4;
            else g.unreached.push_back({at, 4});
        }
        a.by_address[address].push_back(a.functions.size());
        a.functions.push_back(std::move(g));
    }
    return a;
}

Analysis Analyser::run() {
    if (image_.code.empty()) problems_.add(program_.entry, "the program has no code section");
    seed();
    close();
    while (exact() || pairs() || words() || gaps() || confirm()) {}
    return finish();
}

}  // namespace nue::legacy::mips::recomp::analyser
