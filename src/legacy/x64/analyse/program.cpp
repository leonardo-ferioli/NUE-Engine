// What a Program does for itself (program.h).
#include "program.h"

#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace nue::x64recomp {

void Program::problem(uint64_t rva, const char* format, ...) {
    char text[512], where[160] = "";
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    if (rva != kNone) std::snprintf(where, sizeof where, "%s+%" PRIx64 ": ", image.name.c_str(), rva);
    problems.push_back(std::string(where) + text);
}

std::string Program::symbol(uint64_t rva) const {
    if (const Function* f = function_at(rva); f && !f->host_symbol.empty()) return f->host_symbol;
    char text[32];
    std::snprintf(text, sizeof text, "_%08" PRIx64, rva);
    return image.name + text;
}

}  // namespace nue::x64recomp
