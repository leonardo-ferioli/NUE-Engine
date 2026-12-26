// Emit: text (emitter.h).
#include "output.h"

#include <cstdarg>
#include <cstdio>

namespace nue::x64recomp {
namespace {

std::string formatted(const char* format, va_list arguments) {
    va_list again;
    va_copy(again, arguments);
    const int n = std::vsnprintf(nullptr, 0, format, again);
    va_end(again);
    std::string text(n > 0 ? size_t(n) : 0, '\0');
    if (n > 0) std::vsnprintf(text.data(), text.size() + 1, format, arguments);
    return text;
}

}  // namespace

void Emit::line(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    out_.line(formatted(format, arguments));
    va_end(arguments);
}

std::string Emit::format(const char* format, ...) const {
    va_list arguments;
    va_start(arguments, format);
    std::string text = formatted(format, arguments);
    va_end(arguments);
    return text;
}

const char* Emit::type(unsigned bits, bool is_signed) {
    switch (bits) {
    case 8: return is_signed ? "int8_t" : "uint8_t";
    case 16: return is_signed ? "int16_t" : "uint16_t";
    case 32: return is_signed ? "int32_t" : "uint32_t";
    case 64: return is_signed ? "int64_t" : "uint64_t";
    case 128: case 256: return "V256";
    default: return "void";                        // does not compile: a mistake of the family that asked
    }
}

void Emit::problem(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    const std::string why = formatted(format, arguments);
    va_end(arguments);
    char where[96];
    std::snprintf(where, sizeof where, "%s+%llx: ", program.image.name.c_str(), static_cast<unsigned long long>(in.rva));
    out_.problems.push_back(where + why + " (" + text_of(in) + ")");
    trap(why.c_str());
}

}  // namespace nue::x64recomp
