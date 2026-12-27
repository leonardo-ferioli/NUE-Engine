// Bytes one at a time and in blocks, tables, loops that end at a 0, and arguments whose number the callee does not know.
#include "programs.h"

static APART i32 length(const char* s) { const char* p = s; while (*p) ++p; return (i32)(p - s); }
static APART char* copy(char* to, const char* from) { while ((*to = *from++)) ++to; return to; }
static APART i32 compare(const char* a, const char* b) { while (*a && *a == *b) { ++a; ++b; } return (i32)(u8)*a - (i32)(u8)*b; }
static APART const char* find(const char* s, const char* what) {
    for (; *s; ++s) { const char *a = s, *b = what; while (*b && *a == *b) { ++a; ++b; } if (!*b) return s; }
    return 0;
}
static APART void reverse(char* s, i32 n) { for (i32 a = 0, b = n - 1; a < b; ++a, --b) { const char t = s[a]; s[a] = s[b]; s[b] = t; } }
static APART void move(u8* to, const u8* from, i32 n) {
    if (to < from) while (n--) *to++ = *from++;
    else while (n--) to[n] = from[n];
}
static APART int matches(const char* pattern, const char* s) {          // ? and *
    for (; *pattern; ++pattern, ++s) {
        if (*pattern == '*') { while (!matches(pattern + 1, s)) if (!*s++) return 0; return 1; }
        if (!*s || (*pattern != '?' && *pattern != *s)) return 0;
    }
    return !*s;
}
static APART i32 parse(const char** p) {                                // + - * / and brackets
    const char* s = *p;
    i32 value = 0, term = 0, sign = 1;
    char op = 0;
    for (;; ++s) {
        i32 v = 0;
        while (*s == ' ') ++s;
        if (*s == '(') { ++s; v = parse(&s); ++s; }
        else while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
        if (op == '*') term *= v; else if (op == '/') term = v ? term / v : 0; else term = v;
        while (*s == ' ') ++s;
        op = *s;
        if (op == '*' || op == '/') continue;
        value += sign * term;
        sign = op == '-' ? -1 : 1;
        if (op != '+' && op != '-') break;
    }
    *p = s;
    return value;
}
static APART void print(const char* format, ...) {
    __builtin_va_list list;
    __builtin_va_start(list, format);
    for (; *format; ++format) {
        if (*format != '%') { put_char(*format); continue; }
        switch (*++format) {
        case 'd': put_number(__builtin_va_arg(list, i32)); break;
        case 'x': put_hex(__builtin_va_arg(list, u32)); break;
        case 'q': put_long(__builtin_va_arg(list, u64)); break;
        case 'f': put_double(__builtin_va_arg(list, double)); break;
        case 's': put_text(__builtin_va_arg(list, const char*)); break;
        case 'c': put_char((char)__builtin_va_arg(list, int)); break;
        default: put_char('%');
        }
    }
    __builtin_va_end(list);
}
static APART i32 utf8(u32 c, char* to) {
    if (c < 0x80) { to[0] = (char)c; return 1; }
    if (c < 0x800) { to[0] = (char)(0xC0 | c >> 6); to[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { to[0] = (char)(0xE0 | c >> 12); to[1] = (char)(0x80 | (c >> 6 & 63)); to[2] = (char)(0x80 | (c & 63)); return 3; }
    to[0] = (char)(0xF0 | c >> 18); to[1] = (char)(0x80 | (c >> 12 & 63)); to[2] = (char)(0x80 | (c >> 6 & 63)); to[3] = (char)(0x80 | (c & 63));
    return 4;
}

void strings(void) {
    static const char* const words[] = {"", "a", "banana", "band", "bandana", "an", "zebra", "Zebra", "ban"};
    static const char* const patterns[] = {"*", "ban*", "*an", "?an*", "b*n*a", "*z*", "????"};
    static const char* const sums[] = {"1 + 2 * 3", "(1 + 2) * 3", "100 / 7 - 3 * (4 - 9)", "2 * (3 + 4 * (5 - 6 / 2))", "7"};
    char buffer[256];
    for (i32 a = 0; a < COUNT(words); ++a) {
        for (i32 b = 0; b < COUNT(words); ++b) { const i32 c = compare(words[a], words[b]); put_char(c < 0 ? '<' : c > 0 ? '>' : '='); put_char(find(words[a], words[b]) ? 'y' : 'n'); }
        for (i32 p = 0; p < COUNT(patterns); ++p) put_char(matches(patterns[p], words[a]) ? '1' : '0');
        print(" %d %s\n", length(words[a]), words[a]);
    }
    char* const end = copy(copy(copy(buffer, "one "), "two "), "three");
    reverse(buffer, (i32)(end - buffer));
    print("%s\n", buffer);
    move((u8*)buffer + 3, (const u8*)buffer, 14);
    print("%s\n", buffer);
    move((u8*)buffer, (const u8*)buffer + 5, 12);
    print("%s\n", buffer);
    for (i32 n = 0; n < COUNT(sums); ++n) { const char* p = sums[n]; print("%s = %d\n", sums[n], parse(&p)); }
    print("%d %x %q %f %c%% %s\n", -2147483647 - 1, 0xDEADBEEFu, 0x0123456789ABCDEFull, 1.5, 'z', "end");
    static const u32 codes[] = {0x41, 0xE9, 0x20AC, 0x1F600};
    for (i32 n = 0; n < COUNT(codes); ++n) { const i32 size = utf8(codes[n], buffer); for (i32 k = 0; k < size; ++k) put_hex((u8)buffer[k]); put_char('\n'); }
}
