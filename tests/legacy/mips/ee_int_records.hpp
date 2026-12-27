// What a PlayStation 2 answered, as ps2autotests recorded it: the reader of ee_int_*.expected. Those files are tests/cpu/ee_simd/{arithmetic,compare,logic,shuffle,muldiv}.expected and tests/cpu/ee/muldiv.expected of
// https://github.com/unknownbrackets/ps2autotests, commit 97469ffbed8631277b94e28d01dabd702aa97ef3, unchanged but for the ends of the lines, and the constants below are those of shared.h and muldiv.cpp beside them.
// ISC, copyright (c) 2014 ps2autotests project contributors: src/legacy/mips/licenses/unknownbrackets__ps2autotests.txt.
//
//   paddb C_P_S8_A, C_P_S8_B: ff7e91fe 68b3d577 feff7f33 007f92ff                                   operands, rd after it; the highest word first
//   pmaddw 1, 1: abcdef01 cdef0124 89abcdef 9abcdef1 H: ffffffff89abcdef ffffffffabcdef01 L: ...    HI, HI1, LO, LO1 as well
//   pmfhi 53 (C_HILO_PATTERN): ...                                                                  what HI and LO held before; C_HILO where nothing is said
#pragma once

#include "nue_legacy/mips/registers.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

constexpr Reg128 words(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) { return Reg128{{uint64_t(w1) << 32 | w0, uint64_t(w3) << 32 | w2}}; }

struct RecordedPair { const char* name; Reg128 hi, lo; };
inline const RecordedPair kPairs[] = {
    {"C_HILO", Reg128{{0x0123456789ABCDEFull, 0x23456789ABCDEF01ull}}, Reg128{{0x123456789ABCDEF0ull, 0x456789ABCDEF0123ull}}},
    {"C_HILO_ZERO", Reg128{{0, 0}}, Reg128{{0, 0}}},
    {"C_HILO_PATTERN", Reg128{{0, 0}}, Reg128{{0x0000000010001234ull, 0x00000000F000ABCDull}}},
};
inline const Reg128 kGarbage = words(0x1337, 0x1338, 0x1339, 0x133A);
struct RecordedConstant { const char* name; Reg128 value; };
inline const RecordedConstant kConstants[] = {
    {"C_ZERO", words(0, 0, 0, 0)},
    {"C_S16_MAX", words(0x7FFF, 0, 0, 0)},
    {"C_S16_MIN", words(0xFFFF8000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)},
    {"C_S32_MAX", words(0x7FFFFFFF, 0, 0, 0)},
    {"C_S32_MIN", words(0x80000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)},
    {"C_S64_MAX", words(0xFFFFFFFF, 0x7FFFFFFF, 0, 0)},
    {"C_S64_MIN", words(0, 0x80000000, 0xFFFFFFFF, 0xFFFFFFFF)},
    {"C_NEGONE", words(0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)},
    {"C_ONE", words(1, 0, 0, 0)},
    {"C_GARBAGE1", words(0x1337, 0x1338, 0x1339, 0x133A)},
    {"C_GARBAGE2", words(0xDEADBEEF, 0xDEADBEEE, 0xDEADBEED, 0xDEADBEEC)},
    {"C_P_S8_A", words(0x80808080, 0xFFFFFFFF, 0x12345678, 0x7F7F7F7F)},
    {"C_P_S8_B", words(0x80FF127F, 0xFF807F34, 0x567F80FF, 0x7F78FF80)},
    {"C_P_S16_A", words(0x80008000, 0xFFFFFFFF, 0x12345678, 0x7FFF7FFF)},
    {"C_P_S16_B", words(0x8000FFFF, 0x12347FFF, 0xFFFF8000, 0x7FFF5678)},
    {"C_P_S32_A", words(0x80000000, 0xFFFFFFFF, 0x12345678, 0x7FFFFFFF)},
    {"C_P_S32_B", words(0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x12345678)},
    {"C_P_S32_C", words(0x80000000, 0xFFFFFFFF, 0x12345678, 0x7FFFFFFF)},
    {"C_P_S32_D", words(0x7FFFFFFF, 0x12345678, 0xFFFFFFFF, 0x80000000)},
    {"C_P_S32_E", words(0x00000000, 0x7FFFFFFF, 0xFFFFFFFF, 0x80000000)},
    {"C_P_S32_F", words(0xFFFFFFFF, 0x80000000, 0x00000000, 0x7FFFFFFF)},
    {"C_ONEONEONEONE", words(1, 1, 1, 1)},
    {"C_TWOTWOTWOTWO", words(2, 2, 2, 2)},
};

struct Record {
    std::string text;                                            // the line
    std::string operation;                                       // the name, `_` for `.`
    std::vector<Reg128> operands;
    std::vector<uint32_t> numbers;                               // the operands that are numbers, as such: the amount of a shift
    bool constants = false;                                      // the operands have 128 bits that are known. Otherwise they are numbers, made with lui and ori
    bool has_result = false, has_pair = false;
    Reg128 result = {}, hi = {}, lo = {};
    Reg128 hi_before = {}, lo_before = {};
};

// `both_halves`: the program copied a number to the upper half too (pcpyld), as those of ee_simd do. In tests/cpu/ee the upper half was whatever the register had.
inline Record parse_record(const std::string& line, bool both_halves) {
    const auto broken = [&]() { std::printf("a line that this test cannot read: %s\n", line.c_str()); std::exit(1); };
    Record r;
    r.text = line;
    const size_t name = line.find_first_not_of(' '), space = line.find(' ', name), colon = line.find(": ", name);
    if (name == std::string::npos || space == std::string::npos || colon == std::string::npos || space > colon) broken();
    r.operation = line.substr(name, space - name);
    for (char& c : r.operation) if (c == '.') c = '_';

    std::string operands = line.substr(space + 1, colon - space - 1), pair = "C_HILO";
    if (const size_t open = operands.find(" ("); open != std::string::npos) {
        pair = operands.substr(open + 2, operands.size() - open - 3);
        operands.resize(open);
    }
    bool known = false;
    for (const RecordedPair& p : kPairs) if (pair == p.name) { r.hi_before = p.hi; r.lo_before = p.lo; known = true; }
    for (size_t at = 0; at < operands.size();) {
        const size_t comma = operands.find(", ", at), end = comma == std::string::npos ? operands.size() : comma;
        const std::string word = operands.substr(at, end - at);
        at = comma == std::string::npos ? end : comma + 2;
        if (word.compare(0, 2, "C_") == 0) {
            bool found = false;
            for (const RecordedConstant& c : kConstants) if (word == c.name) { r.operands.push_back(c.value); found = r.constants = true; }
            known = known && found;
        } else {
            const uint32_t n = uint32_t(std::strtoll(word.c_str(), nullptr, 10));
            Reg128 v = {};
            set32(v, n);
            v.u64[1] = both_halves ? v.u64[0] : kGarbage.u64[1];
            r.operands.push_back(v);
            r.numbers.push_back(n);
        }
    }
    if (!known) broken();

    const char* rest = line.c_str() + colon + 2;
    unsigned w[4];
    if (std::sscanf(rest, "%8x %8x %8x %8x", &w[3], &w[2], &w[1], &w[0]) == 4) {
        r.has_result = true;
        r.result = words(w[0], w[1], w[2], w[3]);
    }
    if (const char* h = std::strstr(rest, "H: ")) {
        unsigned long long hi, hi1, lo, lo1;
        if (std::sscanf(h, "H: %16llx %16llx L: %16llx %16llx", &hi, &hi1, &lo, &lo1) != 4) broken();
        r.has_pair = true;
        r.hi = Reg128{{hi, hi1}};
        r.lo = Reg128{{lo, lo1}};
    }
    if (!r.has_result && !r.has_pair) broken();
    return r;
}

// Every line of a file that has operands. The ones that say what `op $0, ...` leaves in $0 are all 0; the test has functions of its own for that.
inline std::vector<Record> read_records(const std::string& path, bool both_halves) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { std::printf("cannot open %s\n", path.c_str()); std::exit(1); }
    std::string text;
    char buffer[4096];
    while (const size_t n = std::fread(buffer, 1, sizeof buffer, f)) text.append(buffer, n);
    std::fclose(f);
    std::vector<Record> records;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, 2, "  ") == 0 && line.find("-> $0") == std::string::npos) records.push_back(parse_record(line, both_halves));
    }
    return records;
}

}  // namespace nue::legacy::mips::test
