// What both halves use (text.hpp).
#include "emit/text.hpp"

#include <cstdio>

namespace nue::legacy::ps2::vu_recomp {

namespace {

void append(std::string& to, const char* format, va_list arguments) {
    va_list again;
    va_copy(again, arguments);
    char part[256];
    const int length = std::vsnprintf(part, sizeof part, format, arguments);
    if (length >= 0 && size_t(length) < sizeof part) {
        to.append(part, size_t(length));
    } else if (length >= 0) {
        std::string whole(size_t(length) + 1, '\0');
        std::vsnprintf(whole.data(), whole.size(), format, again);
        to.append(whole.data(), size_t(length));
    }
    va_end(again);
}

}  // namespace

void Text::add(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    append(text, format, arguments);
    va_end(arguments);
}

void Text::line(const char* format, ...) {
    text += "        ";
    va_list arguments;
    va_start(arguments, format);
    append(text, format, arguments);
    va_end(arguments);
    text += '\n';
}

void emit_arrivals(Text& out, const Arrivals& arrivals, const char* before) {
    for (const Arrival& a : arrivals) {
        switch (a.kind) {
        case Arrival::quotient: out.add("%sarrive_q(r, f);\n", before); break;
        case Arrival::elementary: out.add("%sarrive_p(r, f);\n", before); break;
        case Arrival::sticky: out.add("%sarrive_sticky(f, 0x%X);\n", before, unsigned(a.bits)); break;
        }
    }
}

void emit_push(Text& out, const char* name, unsigned versions, unsigned live_after) {
    for (unsigned n = versions; n > 0; --n) if (live_after >> n & 1) out.line("f.%s[%u] = f.%s[%u];", name, n, name, n - 1);
}

}  // namespace nue::legacy::ps2::vu_recomp
