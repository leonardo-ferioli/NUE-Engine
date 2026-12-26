// Where functions start, as far as the image itself says (program.h). The rest turn up while the code is decoded (blocks.cpp).
//
// Strongest first: unwind data (exact extents), the entry point, initializers and exports, the configuration; then pointers that a relocation puts into data, which are
// vtables and callbacks. In an image with unwind data a pointer into code that is not an exact start is left alone: it is a number that happens to look like one.
#include "program.h"

#include <algorithm>

namespace nue::x64recomp {
namespace {

Function* add_start(Program& program, uint64_t rva) {
    if (rva == kNone || !program.image.executable(rva)) return nullptr;
    Function& f = program.functions[rva];
    f.rva = rva;
    return &f;
}

}  // namespace

void find_function_starts(Program& program) {
    const Image& image = program.image;
    const Config& config = program.config;
    for (const UnwindFunction& u : image.unwind) {
        if (u.fragment) continue;                      // build_functions reaches it from its parent
        if (Function* f = add_start(program, u.extent.begin)) f->parts.assign(1, u.extent);
    }
    add_start(program, image.entry);
    for (const uint64_t rva : image.initializers) add_start(program, rva);
    for (const Export& e : image.exports)
        if (e.function) add_start(program, e.rva);
    for (const Extent& e : config.functions) {
        Function* f = add_start(program, e.begin);
        if (!f) { program.problem(e.begin, "the configuration has a function where there is no code"); continue; }
        if (e.end > e.begin) f->parts.assign(1, e);
    }
    for (const auto& [rva, symbol] : config.host_functions) {
        Function* f = add_start(program, rva);
        if (f) f->host_symbol = symbol;
        else program.problem(rva, "the configuration replaces a function where there is no code");
    }
    if (image.unwind.empty()) {
        Decoded d;
        for (const PointerSlot& p : image.pointers)
            if (image.executable(p.target) && decode(image, p.target, d)) add_start(program, p.target);
    }
    // Places a function can be entered at without a jump of its own: they belong to the function whose extent they are in; build_functions looks at them.
    for (auto& [rva, f] : program.functions) {
        f.plain_memory = std::find(config.plain_memory.begin(), config.plain_memory.end(), rva) != config.plain_memory.end();
        f.flags_cross_calls = std::find(config.flags_cross_calls.begin(), config.flags_cross_calls.end(), rva) != config.flags_cross_calls.end();
    }
}

}  // namespace nue::x64recomp
