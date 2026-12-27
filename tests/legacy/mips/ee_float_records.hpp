// What a PlayStation 2 answered, as ps2autotests recorded it: the reader of ee_float_{arithmetic,muldiv,sqrt,convert,compare}.expected. Those files, ee_float_fcr.expected and ee_float_vu0_integer.expected are
// tests/cpu/ee_fpu/*.expected and tests/cpu/vu0_macro/integer.expected of https://github.com/unknownbrackets/ps2autotests, commit 97469ffbed8631277b94e28d01dabd702aa97ef3, unchanged but for the ends of the lines;
// the constants below are those of shared.h beside them. ISC, copyright (c) 2014 ps2autotests project contributors: src/legacy/mips/licenses/unknownbrackets__ps2autotests.txt.
//
//   mul CF_ONE, CF_MAX_MANTISSA: 3ffffffe/+2.00                               operands, the result. Numbers have their value behind them, which is not read
//   madd (3f800000/+1.00) 3f800000/+1.00, 3f800000/+1.00: 40000000/+2.00 (3f800000/+1.00)      first what the accumulator was given, last what it holds
//   eq CF_ZERO, CF_NEGZERO: true
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

struct FloatRecord {
    std::string text;                                            // the line
    std::string operation;                                       // as the guest calls it: madd_s, c_eq_s, cvt_w_s
    std::vector<uint32_t> operands;
    uint32_t acc = 0, acc_after = 0, result = 0;
    bool has_acc = false, has_acc_after = false;
};

// Every line of a file. A line that cannot be read ends the test.
inline std::vector<std::string> recorded_lines(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { std::printf("cannot open %s\n", path.c_str()); std::exit(1); }
    std::string text;
    char buffer[4096];
    while (const size_t n = std::fread(buffer, 1, sizeof buffer, f)) text.append(buffer, n);
    std::fclose(f);
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

inline FloatRecord parse_float_record(const std::string& line) {
    const auto broken = [&]() { std::printf("a line that this test cannot read: %s\n", line.c_str()); std::exit(1); };
    const auto number = [&](const std::string& word) -> uint32_t {
        static const struct { const char* name; uint32_t value; } constants[] = {
            {"CF_ZERO", 0x00000000}, {"CF_NEGZERO", 0x80000000}, {"CF_MAX", 0x7FFFFFFF}, {"CF_MIN", 0xFFFFFFFF}, {"CF_MAX_MANTISSA", 0x3FFFFFFF}, {"CF_MAX_EXP", 0x7F800001}, {"CF_MIN_EXP", 0x00000001},
            {"CF_NEGONE", 0xBF800000}, {"CF_ONE", 0x3F800000}, {"CF_GARBAGE1", 0x00001337}, {"CF_GARBAGE2", 0xDEADBEEF}, {"true", 1}, {"false", 0},
        };
        for (const auto& c : constants) if (word == c.name) return c.value;
        unsigned v = 0;
        if (word.size() < 9 || word[8] != '/' || std::sscanf(word.c_str(), "%8x/", &v) != 1) broken();
        return v;
    };
    FloatRecord r;
    r.text = line;
    const size_t space = line.find(' ', 2), colon = line.find(": ");
    if (space == std::string::npos || colon == std::string::npos || space > colon) broken();
    r.operation = line.substr(2, space - 2);
    if (r.operation == "eq" || r.operation == "f" || r.operation == "le" || r.operation == "lt") r.operation = "c_" + r.operation + "_s";
    else if (r.operation == "cvt.w.s") r.operation = "cvt_w_s";
    else if (r.operation == "cvt.s.w") r.operation = "cvt_s_w";
    else r.operation += "_s";

    std::string operands = line.substr(space + 1, colon - space - 1), result = line.substr(colon + 2);
    if (operands[0] == '(') {
        const size_t close = operands.find(") ");
        if (close == std::string::npos) broken();
        r.acc = number(operands.substr(1, close - 1));
        r.has_acc = true;
        operands.erase(0, close + 2);
    }
    for (size_t at = 0; at < operands.size();) {
        const size_t comma = operands.find(", ", at), end = comma == std::string::npos ? operands.size() : comma;
        r.operands.push_back(number(operands.substr(at, end - at)));
        at = comma == std::string::npos ? end : comma + 2;
    }
    if (const size_t open = result.find(" ("); open != std::string::npos) {
        r.acc_after = number(result.substr(open + 2, result.size() - open - 3));
        r.has_acc_after = true;
        result.resize(open);
    }
    r.result = number(result);
    if (r.operands.empty() || r.operands.size() > 2) broken();
    return r;
}

inline std::vector<FloatRecord> read_float_records(const std::string& path) {
    std::vector<FloatRecord> records;
    for (const std::string& line : recorded_lines(path)) if (line.compare(0, 2, "  ") == 0) records.push_back(parse_float_record(line));
    return records;
}

// The five files, with how many lines each has
struct FloatFile { const char* name; size_t lines; };
inline constexpr FloatFile kFloatFiles[] = {{"arithmetic.expected", 273}, {"muldiv.expected", 344}, {"sqrt.expected", 60}, {"convert.expected", 64}, {"compare.expected", 160}};

}  // namespace nue::legacy::mips::test
