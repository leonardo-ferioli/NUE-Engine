// What a Program does for itself, and whose an address is (program.h).
#include "program.h"

#include <algorithm>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <utility>

namespace nue::x64recomp {
namespace {

std::string message(const Image& image, uint64_t rva, const char* format, va_list arguments) {
    char text[512], where[160] = "";
    std::vsnprintf(text, sizeof text, format, arguments);
    if (rva != kNone) std::snprintf(where, sizeof where, "%s+%" PRIx64 ": ", image.name.c_str(), rva);
    return std::string(where) + text;
}

}  // namespace

void Program::problem(uint64_t rva, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    problems.push_back(message(image, rva, format, arguments));
    va_end(arguments);
}

void Program::problem_in(Function& function, uint64_t rva, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    std::string text = message(image, rva, format, arguments);
    va_end(arguments);
    if (std::find(function.problems.begin(), function.problems.end(), text) == function.problems.end()) function.problems.push_back(std::move(text));
}

void Program::note(uint64_t rva, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    notes.push_back(message(image, rva, format, arguments));
    va_end(arguments);
}

std::string Program::symbol(uint64_t rva) const {
    if (const Function* f = function_at(rva); f && !f->host_symbol.empty()) return f->host_symbol;
    char text[32];
    std::snprintf(text, sizeof text, "_%08" PRIx64, rva);
    return image.name + text;
}

// Two tables that touch stay two entries: where one begins the other one ends, and that is how long a table without a check can be (jump_tables.cpp).
bool Program::add_data(uint64_t begin, uint64_t end) {
    if (begin >= end) return false;
    auto it = std::upper_bound(data_in_code.begin(), data_in_code.end(), begin, [](uint64_t v, const Extent& e) { return v < e.begin; });
    if (it != data_in_code.begin() && std::prev(it)->end > begin) --it;
    if (it != data_in_code.end() && it->begin <= begin && it->end >= end) return false;
    auto last = it;
    for (; last != data_in_code.end() && last->begin < end; ++last) {
        begin = std::min(begin, last->begin);
        end = std::max(end, last->end);
    }
    data_in_code.insert(data_in_code.erase(it, last), Extent{begin, end});
    return true;
}

bool Program::is_data(uint64_t rva) const {
    const auto it = std::upper_bound(data_in_code.begin(), data_in_code.end(), rva, [](uint64_t v, const Extent& e) { return v < e.begin; });
    return it != data_in_code.begin() && rva < std::prev(it)->end;
}

const UnwindFunction* unwind_at(const Image& image, uint64_t rva) {
    const auto it = std::upper_bound(image.unwind.begin(), image.unwind.end(), rva, [](uint64_t v, const UnwindFunction& u) { return v < u.extent.begin; });
    return it != image.unwind.begin() && rva < std::prev(it)->extent.end ? &*std::prev(it) : nullptr;
}

uint64_t next_unwind(const Image& image, uint64_t rva) {
    const auto it = std::upper_bound(image.unwind.begin(), image.unwind.end(), rva, [](uint64_t v, const UnwindFunction& u) { return v < u.extent.begin; });
    return it == image.unwind.end() ? kNone : it->extent.begin;
}

const Function* owner_of(const Program& program, uint64_t rva, const Function* but) {
    const auto reads = [&](const Function& f) {
        if (&f == but) return false;
        const auto it = std::upper_bound(f.steps.begin(), f.steps.end(), rva, [](uint64_t v, const Step& s) { return v < s.rva; });
        return it != f.steps.begin() && rva < std::prev(it)->next();
    };
    if (const UnwindFunction* u = unwind_at(program.image, rva))
        if (const Function* f = program.function_at(u->fragment ? u->parent : u->extent.begin); f && reads(*f)) return f;
    auto it = program.functions.upper_bound(rva);
    for (unsigned i = 0; i < 16 && it != program.functions.begin(); ++i)
        if (--it; reads(it->second)) return &it->second;
    return nullptr;
}

bool covers(const Program& program, const Function& function, uint64_t rva) {
    if (!function.parts.empty()) {
        for (const Extent& e : function.parts)
            if (rva >= e.begin && rva < e.end) return true;
        return rva == function.rva;
    }
    if (rva <= function.rva) return rva == function.rva;
    const auto next = program.functions.upper_bound(function.rva);
    if (next != program.functions.end() && next->first < rva) return false;
    const Image& image = program.image;
    const Section* s = image.section_of(function.rva);
    if (!s || rva - s->rva >= s->size) return false;
    if (image.unwind.empty()) return true;
    // In an image with unwind data it is a function between two entries, or a place in one of them that another function jumps to.
    if (const UnwindFunction* around = unwind_at(image, function.rva)) return rva < around->extent.end;
    return rva < next_unwind(image, function.rva);
}

bool inside(const Program& program, const Function& function, uint64_t rva) {
    return rva == function.rva || (covers(program, function, rva) && program.functions.count(rva) == 0);
}

bool jump_stays(const Program& program, const Function& function, uint64_t rva) {
    if (!covers(program, function, rva)) return false;
    if (!function.parts.empty() || rva == function.rva || rva % 16 != 0) return true;
    uint8_t before = 0;
    return !program.image.read(rva - 1, before) || before != 0xCC;
}

}  // namespace nue::x64recomp
