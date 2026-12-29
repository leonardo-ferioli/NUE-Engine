// Where functions begin, from everything that says so for certain: unwind records, symbols, the options, stubs. The rest follows from them (find.cpp, gaps.cpp).
#include "a64/analyse/find.hpp"
#include "a64/analyse/eh_frame.hpp"
#include "a64/analyse/names.hpp"

namespace nue::legacy::arm::tool::a64::find {

bool Finder::add(uint32_t offset, uint32_t size, bool hard, bool guess, Source source) {
    size = size ? std::max(size & ~3u, 4u) : 0;
    const auto it = starts_.find(offset);
    if (it == starts_.end()) {
        if (guess && rejected_.count(offset)) return false;
        rejected_.erase(offset);
        Start s;
        s.size = size;
        s.source = source;
        s.hard = hard;
        s.guess = guess;
        starts_.emplace(offset, std::move(s));
        return true;
    }
    Start& s = it->second;
    s.source = std::max(s.source, source);
    bool news = false;
    if (size && !s.size) { s.size = size; s.again = news = true; }
    if (hard && !s.hard) s.hard = news = true;
    if (!guess && s.guess) { s.guess = false; news = true; }            // and what it leads to: sweep()
    return news;
}

void Finder::gather() {
    const Program& p = unit_.program;
    const Options& o = unit_.options;
    const auto name = [&](uint64_t offset, const std::string& text) {
        if (!module_.code.has(int64_t(offset)) || text.empty()) return;
        if (never_returns(text)) module_.mark(uint32_t(offset), Module::Silent);
        if (returns_twice(text)) twice_names_.insert(uint32_t(offset));
    };
    UnwindTables unwound = read_unwind_tables(p);                       // first: their sizes are the compiler's own
    for (std::string& text : unwound.problems) unit_.problems.push_back("unwind tables: " + std::move(text));
    for (std::string& text : unwound.notes) unit_.notes.push_back("unwind tables: " + std::move(text));
    for (Unwound& f : unwound.functions) {
        if (!module_.code.runs(f.start)) { unit_.note("unwind tables: a function at {:X}, where there is no instruction", f.start); continue; }
        add(f.start, f.size, true, false, Source::Unwound);
        if (!f.pads.empty()) module_.pads[f.start] = std::move(f.pads);
    }
    for (const Function& f : p.functions) {
        if (!module_.code.runs(f.address > 0xFFFFFFFF ? -1 : int64_t(f.address))) {
            if (!f.guess) unit_.note("the program names a function {} at {:X}, where there is no instruction", f.name.empty() ? "without a name" : f.name, f.address);
            continue;
        }
        add(uint32_t(f.address), uint32_t(std::min<uint64_t>(f.size, 0x7FFFFFFC)), !f.guess, f.guess, f.guess ? Source::Listed : Source::Symbol);
        name(f.address, f.name);
    }
    if (p.entry != kNowhere && module_.code.runs(int64_t(p.entry))) add(uint32_t(p.entry), 0, true, false, Source::Symbol);
    for (const uint64_t e : o.entries) {
        if (module_.code.runs(int64_t(e))) add(uint32_t(e), 0, true, false, Source::Option);
        else unit_.problem("entries: there is no code at {:X}", e);
    }
    for (const auto& [address, size] : o.functions) {
        if (!module_.code.runs(int64_t(address))) { unit_.problem("[[function]]: there is no code at {:X}", address); continue; }
        add(uint32_t(address), 0, true, false, Source::Option);
        starts_[uint32_t(address)].size = uint32_t(std::clamp<uint64_t>(size & ~uint64_t(3), 4, 0x7FFFFFFC));       // over what the tables say
    }
    for (const auto& [at, targets] : o.switches) {
        if (module_.code.flow(int64_t(at)) != Flow::Jump) unit_.problem("[[switch]]: there is no br at {:X}", at);
        for (const uint64_t t : targets) if (!module_.code.runs(int64_t(t))) unit_.problem("[[switch]] at {:X}: there is no code at {:X}", at, t);
    }
    for (const uint64_t f : o.no_return) if (module_.code.has(int64_t(f))) module_.mark(uint32_t(f), Module::Silent);
    stubs();
}

// adrp x16; ldr x17, [x16, #]; add x16, x16, #; br x17: lld and GNU ld write the same. Behind `bti c` the emitter does not know the form; it is a function like any other then.
void Finder::stubs() {
    for (const Code::Region& r : module_.code.regions()) {
        for (size_t k = 0; k + 3 < r.words.size(); ++k) {
            const uint32_t w = r.words[k];
            if ((w & 0x9F00001F) != 0x90000010 || (r.words[k + 1] & 0xFFC003FF) != 0xF9400211 || (r.words[k + 2] & 0xFFC003FF) != 0x91000210 || r.words[k + 3] != 0xD61F0220) continue;
            const uint32_t offset = r.begin + uint32_t(k * 4);
            const uint64_t page = uint64_t(int64_t(offset & ~0xFFFu) + int64_t(extended((w >> 5 & 0x7FFFF) << 2 | (w >> 29 & 3), 21)) * 4096), slot = page + (r.words[k + 1] >> 10 & 0xFFF) * 8;
            const int import = module_.memory.import(slot);
            const bool marked = k && r.words[k - 1] == 0xD503245F;
            const uint32_t start = marked ? offset - 4 : offset;
            add(start, marked ? 20 : 16, true, false, Source::Stub);
            if (import < 0) continue;
            const std::string& name = unit_.program.imports[size_t(import)].name;
            if (!marked) module_.stubs[offset] = uint32_t(import);
            if (never_returns(name)) module_.mark(start, Module::Silent);
            if (returns_twice(name)) twice_names_.insert(start);
        }
    }
}

}  // namespace nue::legacy::arm::tool::a64::find
