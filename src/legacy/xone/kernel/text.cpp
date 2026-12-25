// Text conversion. The console's code page is 1252 for the ANSI functions; UTF-8 is the other one titles use.
#include "kernel/api.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xone::kernel {
namespace {

constexpr char16_t kHigh1252[32] = {0x20AC, 0x81, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D, 0x017D, 0x8F,
                                    0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D, 0x017E, 0x0178};

// Decodes one character; invalid sequences give 0xFFFD and advance as Windows does: past the bytes that were a correct beginning.
uint32_t next_utf8(const uint8_t* p, size_t left, size_t& used, bool& valid) {
    valid = true;
    used = 1;
    const uint8_t a = p[0];
    if (a < 0x80) return a;
    int more = a >= 0xC2 && a <= 0xDF ? 1 : (a & 0xF0) == 0xE0 ? 2 : a >= 0xF0 && a <= 0xF4 ? 3 : 0;
    if (!more) { valid = false; return 0xFFFD; }
    uint32_t v = a & (0x3F >> more);
    for (int i = 1; i <= more; ++i) {
        uint8_t low = 0x80, high = 0xBF;
        if (i == 1) { if (a == 0xE0) low = 0xA0; else if (a == 0xED) high = 0x9F; else if (a == 0xF0) low = 0x90; else if (a == 0xF4) high = 0x8F; }
        if (size_t(i) >= left || p[i] < low || p[i] > high) {
            if (size_t(i) < left && i == 1 && p[i] >= 0x80 && p[i] <= 0xBF) used = 2;       // a continuation byte that this beginning cannot have goes with it
            valid = false;
            return 0xFFFD;
        }
        v = v << 6 | (p[i] & 0x3F);
        used = size_t(i) + 1;
    }
    return v;
}
bool known(uint32_t& page) { if (page == 0 || page == 1 || page == 3) page = 1252; return page == 1252 || page == 65001 || page == 20127 || page == 28591; }

}  // namespace

std::string utf8(const char16_t* text, size_t length) {
    std::string out;
    out.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        uint32_t v = text[i];
        if (v >= 0xD800 && v < 0xDC00 && i + 1 < length && text[i + 1] >= 0xDC00 && text[i + 1] < 0xE000) v = 0x10000 + ((v - 0xD800) << 10) + (text[++i] - 0xDC00);
        else if (v >= 0xD800 && v < 0xE000) v = 0xFFFD;
        if (v < 0x80) out += char(v);
        else if (v < 0x800) { out += char(0xC0 | v >> 6); out += char(0x80 | (v & 63)); }
        else if (v < 0x10000) { out += char(0xE0 | v >> 12); out += char(0x80 | (v >> 6 & 63)); out += char(0x80 | (v & 63)); }
        else { out += char(0xF0 | v >> 18); out += char(0x80 | (v >> 12 & 63)); out += char(0x80 | (v >> 6 & 63)); out += char(0x80 | (v & 63)); }
    }
    return out;
}
std::u16string utf16(const char* text, size_t length) {
    std::u16string out;
    out.reserve(length);
    for (size_t i = 0; i < length;) {
        size_t used; bool valid;
        const uint32_t v = next_utf8(reinterpret_cast<const uint8_t*>(text) + i, length - i, used, valid);
        if (v >= 0x10000) { out += char16_t(0xD800 + ((v - 0x10000) >> 10)); out += char16_t(0xDC00 + ((v - 0x10000) & 0x3FF)); }
        else out += char16_t(v);
        i += used;
    }
    return out;
}

int32_t MultiByteToWideChar(uint32_t page, uint32_t flags, const char* in, int32_t in_bytes, char16_t* out, int32_t capacity) {
    if (!in || !in_bytes || in_bytes < -1 || capacity < 0 || (capacity && !out) || !known(page)) return fail(ERROR_INVALID_PARAMETER_);
    if (page == 65001 ? flags & ~9u : flags & ~0xFu) return fail(ERROR_INVALID_FLAGS_);
    const size_t length = in_bytes < 0 ? std::strlen(in) + 1 : size_t(in_bytes);
    int64_t n = 0;
    const auto put = [&](char16_t v) { if (capacity) { if (n >= capacity) return false; out[n] = v; } ++n; return true; };
    for (size_t i = 0; i < length;) {
        const uint8_t b = uint8_t(in[i]);
        if (page != 65001) {
            ++i;
            if (!put(page == 1252 && b >= 0x80 && b < 0xA0 ? kHigh1252[b - 0x80] : page == 20127 ? b & 0x7F : b)) return fail(ERROR_INSUFFICIENT_BUFFER_);
            continue;
        }
        size_t used; bool valid;
        const uint32_t v = next_utf8(reinterpret_cast<const uint8_t*>(in) + i, length - i, used, valid);
        if (!valid && flags & 8) return fail(ERROR_NO_UNICODE_TRANSLATION_);
        i += used;
        if (v >= 0x10000) {
            if (capacity && n + 2 > capacity) return fail(ERROR_INSUFFICIENT_BUFFER_);
            put(char16_t(0xD800 + ((v - 0x10000) >> 10))); put(char16_t(0xDC00 + ((v - 0x10000) & 0x3FF)));
        } else if (!put(char16_t(v))) return fail(ERROR_INSUFFICIENT_BUFFER_);
    }
    return int32_t(n);
}

int32_t WideCharToMultiByte(uint32_t page, uint32_t flags, const char16_t* in, int32_t in_length, char* out, int32_t capacity, const char* missing, Bool* used_default) {
    if (!in || !in_length || in_length < -1 || capacity < 0 || (capacity && !out) || !known(page)) return fail(ERROR_INVALID_PARAMETER_);
    if (page == 65001 && (missing || used_default)) return fail(ERROR_INVALID_PARAMETER_);
    if (page == 65001 && flags & ~0x80u) return fail(ERROR_INVALID_FLAGS_);
    size_t length = size_t(in_length);
    if (in_length < 0) { length = 0; while (in[length]) ++length; ++length; }
    if (used_default) *used_default = 0;
    if (page == 65001) {
        if (flags & 0x80) for (size_t i = 0; i < length; ++i) {
            if (in[i] < 0xD800 || in[i] > 0xDFFF) continue;
            if (in[i] < 0xDC00 && i + 1 < length && in[i + 1] >= 0xDC00 && in[i + 1] <= 0xDFFF) { ++i; continue; }
            return fail(ERROR_NO_UNICODE_TRANSLATION_);
        }
        const std::string text = utf8(in, length);
        if (!capacity) return int32_t(text.size());
        if (text.size() > size_t(capacity)) return fail(ERROR_INSUFFICIENT_BUFFER_);
        std::memcpy(out, text.data(), text.size());
        return int32_t(text.size());
    }
    if (capacity && length > size_t(capacity)) return fail(ERROR_INSUFFICIENT_BUFFER_);
    for (size_t i = 0; i < length; ++i) {
        const char16_t v = in[i];
        int byte = v < 0x80 || (page != 20127 && v >= 0xA0 && v < 0x100) || (page == 28591 && v < 0x100) ? v : -1;
        if (byte < 0 && page == 1252) for (int k = 0; k < 32; ++k) if (kHigh1252[k] == v) byte = 0x80 + k;
        if (byte < 0) { byte = uint8_t(missing ? *missing : '?'); if (used_default) *used_default = 1; }     // no "best fit" table: Windows turns some into a similar letter
        if (capacity) out[i] = char(byte);
    }
    return int32_t(length);
}

int32_t GetUserDefaultLocaleName(char16_t* out, int32_t capacity) {
    const std::u16string name = utf16(configuration().locale);
    if (!out || capacity < int32_t(name.size() + 1)) return fail(ERROR_INSUFFICIENT_BUFFER_);
    std::copy_n(name.c_str(), name.size() + 1, out);
    return int32_t(name.size() + 1);
}
// The languages the console's system was sold in; a language alone means its first region. Numbers from the public table of language identifiers ([MS-LCID]).
uint32_t LocaleNameToLCID(const char16_t* name, uint32_t) {
    static constexpr struct { const char* name; uint32_t id; } kLocales[] = {
        {"en-us", 0x409}, {"en-gb", 0x809}, {"en-au", 0xC09}, {"en-ca", 0x1009}, {"en-nz", 0x1409}, {"en-ie", 0x1809}, {"en-za", 0x1C09}, {"en-in", 0x4009}, {"en-sg", 0x4809}, {"en-hk", 0x3C09}, {"en", 0x409},
        {"es-es", 0xC0A}, {"es-mx", 0x80A}, {"es-ar", 0x2C0A}, {"es-co", 0x240A}, {"es-cl", 0x340A}, {"es-us", 0x540A}, {"es", 0xC0A}, {"fr-fr", 0x40C}, {"fr-ca", 0xC0C}, {"fr-be", 0x80C}, {"fr-ch", 0x100C}, {"fr", 0x40C},
        {"de-de", 0x407}, {"de-at", 0xC07}, {"de-ch", 0x807}, {"de", 0x407}, {"it-it", 0x410}, {"it-ch", 0x810}, {"it", 0x410}, {"pt-br", 0x416}, {"pt-pt", 0x816}, {"pt", 0x416}, {"ja-jp", 0x411}, {"ja", 0x411},
        {"ko-kr", 0x412}, {"ko", 0x412}, {"zh-cn", 0x804}, {"zh-tw", 0x404}, {"zh-hk", 0xC04}, {"zh-sg", 0x1004}, {"ru-ru", 0x419}, {"ru", 0x419}, {"pl-pl", 0x415}, {"pl", 0x415}, {"nl-nl", 0x413}, {"nl-be", 0x813}, {"nl", 0x413},
        {"sv-se", 0x41D}, {"sv", 0x41D}, {"da-dk", 0x406}, {"da", 0x406}, {"nb-no", 0x414}, {"no", 0x414}, {"fi-fi", 0x40B}, {"fi", 0x40B}, {"cs-cz", 0x405}, {"cs", 0x405}, {"hu-hu", 0x40E}, {"hu", 0x40E}, {"el-gr", 0x408}, {"el", 0x408},
        {"tr-tr", 0x41F}, {"tr", 0x41F}, {"sk-sk", 0x41B}, {"sk", 0x41B}, {"ar-ae", 0x3801}, {"ar-sa", 0x401}, {"ar", 0x401}, {"he-il", 0x40D}, {"he", 0x40D}, {"", 0x7F}};
    std::string key = name ? utf8(name) : configuration().locale;
    for (char& ch : key) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32);
    for (const auto& l : kLocales) if (key == l.name) return l.id;
    set_last_error(ERROR_INVALID_PARAMETER_);
    return 0;
}

}  // namespace nue::legacy::xone::kernel
