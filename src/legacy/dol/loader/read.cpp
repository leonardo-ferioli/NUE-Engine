#include "read.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::dol::loader {

bool give(std::string* error, const char* format, ...) {
    if (!error) return false;
    char text[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    *error = text;
    return false;
}

}  // namespace nue::legacy::dol::loader
