#include "rtl/format.hpp"

#include <cstdio>

namespace nue::legacy::xbox::system {

// %[flags][width][.precision][h l w I64 I32 ll]type, with the types of the Microsoft library: d i u o x X p c C s S Z f e g.
std::string format(Kernel& k, uint32_t text, VarArgs arguments) {
    std::string out;
    if (!text) return out;
    for (const char* p = k.ptr<char>(text); *p;) {
        if (*p != '%') { out += *p++; continue; }
        const char* begin = p++;
        std::string spec = "%";
        int width = -1, precision = -1;
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0') spec += *p++;
        const auto number = [&](int& n) {
            if (*p == '*') { n = arguments.next<int32_t>(); ++p; return; }
            if (*p >= '0' && *p <= '9') for (n = 0; *p >= '0' && *p <= '9'; ++p) n = std::min(n * 10 + (*p - '0'), 4096);
        };
        number(width);
        if (width < -1) { spec += '-'; width = -width; }
        if (*p == '.') { ++p; precision = 0; number(precision); }
        bool wide = false, narrow = false, big = false;
        for (;; ++p) {
            if (p[0] == 'I' && p[1] == '6' && p[2] == '4') { big = true; p += 2; }
            else if (p[0] == 'I' && p[1] == '3' && p[2] == '2') p += 2;
            else if (p[0] == 'l' && p[1] == 'l') { big = true; ++p; }
            else if (*p == 'l' || *p == 'w') wide = true;
            else if (*p == 'h') narrow = true;
            else break;
        }
        if (width >= 0) spec += std::to_string(std::min(width, 4096));
        if (precision >= 0) spec += "." + std::to_string(std::min(precision, 4096));
        const auto print = [&](const char* type, auto value) {
            const std::string f = spec + type;
            const int n = std::snprintf(nullptr, 0, f.c_str(), value);
            if (n <= 0) return;
            const size_t at = out.size();
            out.resize(at + size_t(n) + 1);
            std::snprintf(out.data() + at, size_t(n) + 1, f.c_str(), value);
            out.resize(at + size_t(n));
        };
        const auto units = [&](uint32_t address, size_t longest) {          // UTF-16 to one byte each: what the console's font has
            std::string s;
            for (const uint16_t* u = k.ptr<uint16_t>(address); s.size() < longest && *u; ++u) s += *u < 256 ? char(*u) : '?';
            return s;
        };
        const char type = *p ? *p++ : 0;
        switch (type) {
        case 'd': case 'i':
            if (big) print("lld", static_cast<long long>(arguments.next<int64_t>()));
            else { const int32_t v = arguments.next<int32_t>(); print("d", narrow ? int(int16_t(v)) : int(v)); }
            break;
        case 'u': case 'o': case 'x': case 'X': {
            const char length[] = {'l', 'l', type, 0};
            uint64_t v = big ? arguments.next<uint64_t>() : arguments.next<uint32_t>();
            if (narrow) v &= 0xFFFF;
            print(length, static_cast<unsigned long long>(v));
            break;
        }
        case 'p': spec = "%08"; print("X", unsigned(arguments.next<uint32_t>())); break;
        case 'c': case 'C': print("c", int(uint8_t(arguments.next<uint32_t>()))); break;
        case 's': case 'S': {
            const uint32_t s = arguments.next<uint32_t>();
            const size_t longest = precision >= 0 ? size_t(precision) : size_t(1) << 20;
            if (!s) print("s", "(null)");
            else if (wide || (type == 'S' && !narrow)) print("s", units(s, longest).c_str());
            else print("s", k.ptr<char>(s));
            break;
        }
        case 'Z': {                                                         // a counted string: AnsiString, or UnicodeString with l or w
            const uint32_t s = arguments.next<uint32_t>();
            if (!s) break;
            if (wide) out += units(k.ptr<UnicodeString>(s)->Buffer, k.ptr<UnicodeString>(s)->Length / 2u);
            else out += k.text(s);
            break;
        }
        case 'f': case 'e': case 'E': case 'g': case 'G': { const char t[] = {type, 0}; print(t, arguments.next<double>()); break; }
        case '%': out += '%'; break;
        default: out.append(begin, size_t(p - begin)); break;
        }
    }
    return out;
}

}  // namespace nue::legacy::xbox::system
