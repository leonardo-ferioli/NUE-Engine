// Where functions start, as far as the image itself says (program.h). The rest turn up while the code is decoded (blocks.cpp) or read as one (guesses.cpp).
//
// Unwind data has exact extents. The entries that are a fragment of a function (a cold block moved away, on Windows) become parts of it: a jump there stays
// inside.
#include "program.h"

#include <algorithm>

namespace nue::x64recomp {
namespace {

bool listed(const std::vector<uint64_t>& list, uint64_t rva) { return std::binary_search(list.begin(), list.end(), rva); }

void add_part(Function& f, const Extent& part) {
    for (Extent& e : f.parts)
        if (e.begin == part.begin) { e.end = std::max(e.end, part.end); return; }
    const auto after = std::upper_bound(f.parts.begin(), f.parts.end(), part.begin, [](uint64_t v, const Extent& e) { return v < e.begin; });
    f.parts.insert(after, part);
}

}  // namespace

Function* add_function(Program& program, uint64_t rva, Origin origin) {
    const Image& image = program.image;
    if (rva == kNone || !image.executable(rva)) return nullptr;
    const auto [it, made] = program.functions.try_emplace(rva);
    Function& f = it->second;
    if (!made) { f.origin = std::max(f.origin, origin); return &f; }
    f.rva = rva;
    f.origin = origin;
    const Config& config = program.config;
    f.plain_memory = listed(config.plain_memory, rva);
    f.flags_cross_calls = listed(config.flags_cross_calls, rva);
    f.no_return = listed(config.no_return, rva);
    Decoded first;
    if (!image.imports.empty() && decode(image, rva, first) && (!first.is(ZYDIS_MNEMONIC_ENDBR64) || decode(image, first.next(), first)) &&
        first.is(ZYDIS_MNEMONIC_JMP))
        f.thunk = import_of(image, first);
    if (f.thunk && never_returns(program, f.thunk->name)) f.no_return = true;
    return &f;
}

void find_function_starts(Program& program) {
    const Image& image = program.image;
    const Config& config = program.config;
    // A configuration that a port has frozen (report.cpp) names every function that does not return and every table: too many to look through at each call.
    Config& lists = program.config;
    for (std::vector<uint64_t>* list : {&lists.no_return, &lists.plain_memory, &lists.flags_cross_calls}) std::sort(list->begin(), list->end());
    std::stable_sort(lists.jump_tables.begin(), lists.jump_tables.end(), [](const ManualJumpTable& a, const ManualJumpTable& b) { return a.jump < b.jump; });
    for (const UnwindFunction& u : image.unwind)
        if (!u.fragment)
            if (Function* f = add_function(program, u.extent.begin, Origin::Image)) add_part(*f, u.extent);
    for (const UnwindFunction& u : image.unwind) {
        if (!u.fragment) continue;
        Function* f = program.function_at(u.parent);
        if (!f) f = add_function(program, u.extent.begin, Origin::Image);              // the function it belongs to is not in the table: it stands for itself
        if (f) add_part(*f, u.extent);
    }
    add_function(program, image.entry, Origin::Image);
    for (const uint64_t rva : image.initializers) add_function(program, rva, Origin::Image);
    for (const Export& e : image.exports)
        if (e.function) add_function(program, e.rva, Origin::Image);
    for (const Extent& e : config.functions) {
        Function* f = add_function(program, e.begin, Origin::Image);
        if (!f) { program.problem(e.begin, "the configuration has a function where there is no code"); continue; }
        if (e.end <= e.begin) continue;                // the configuration knows better where it ends; its fragments stay
        f->parts.erase(std::remove_if(f->parts.begin(), f->parts.end(), [&](const Extent& p) { return p.begin == e.begin; }), f->parts.end());
        add_part(*f, e);
    }
    for (const uint64_t rva : config.no_return)
        if (!add_function(program, rva, Origin::Image)) program.problem(rva, "the configuration says that a function never returns, and there is no code");
    for (const auto& [rva, symbol] : config.host_functions) {
        Function* f = add_function(program, rva, Origin::Image);
        if (f) f->host_symbol = symbol;
        else program.problem(rva, "the configuration replaces a function where there is no code");
    }
    // Places a function can be entered at without a jump of its own: they belong to the function that has them, and build_functions looks for them there.
    std::vector<uint64_t>& points = program.resume_points;
    points = config.resume_points;
    for (const ResumePoint& r : image.resume_points) points.push_back(r.rva);
    std::sort(points.begin(), points.end());
    points.erase(std::unique(points.begin(), points.end()), points.end());
}

}  // namespace nue::x64recomp
