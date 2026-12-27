#include "programs.h"

static char* at;
static char* end;

void put_char(char c) { if (at < end) *at++ = c; }
void put_text(const char* s) { while (*s) put_char(*s++); }
void put_hex(u32 v) { for (int n = 28; n >= 0; n -= 4) put_char("0123456789ABCDEF"[v >> n & 15]); }
void put_long(u64 v) { put_hex((u32)(v >> 32)); put_hex((u32)v); }
void put_number(i32 v) {
    char digits[12];
    int n = 0;
    u32 rest = v < 0 ? 0u - (u32)v : (u32)v;
    do digits[n++] = (char)('0' + rest % 10); while (rest /= 10);
    if (v < 0) put_char('-');
    while (n) put_char(digits[--n]);
}
void put_double(double v) { union { double d; u64 u; } b; b.d = v; put_long(b.u); }
void put_float(float v) { union { float f; u32 u; } b; b.f = v; put_hex(b.u); }
void put_line(const char* name, u32 v) { put_text(name); put_char(' '); put_hex(v); put_char('\n'); }

static Program* const all[] = {checksums, sorting, wide_numbers, matrices, strings, function_pointers, switches, conversions,
#ifdef GUEST
    exceptions,
#endif
};

int run_program(int which, char* out, int size) {
    at = out;
    end = out + size;
    if (which < 0 || which >= COUNT(all)) return -1;
    all[which]();
    return (int)(at - out);
}
