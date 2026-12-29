#include "sheet.hpp"

#include <algorithm>

namespace nue::legacy::dreamcast {

bool read_lines(ByteSource& file, std::vector<std::string>* lines) {
    constexpr uint64_t kLongest = 1 << 20;
    if (file.size() > kLongest) return false;
    std::string text(size_t(file.size()), '\0');
    if (!file.read(0, text.data(), text.size()) || text.find('\0') != std::string::npos) return false;
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);       // the mark that some editors put before UTF-8
    std::string line;
    for (const char c : text) {
        if (c != '\n' && c != '\r') { line += c; continue; }
        lines->push_back(line);
        line.clear();
    }
    lines->push_back(line);
    return true;
}

std::vector<std::string> words_of(const std::string& line) {
    std::vector<std::string> words;
    for (size_t i = 0; i < line.size();) {
        if (line[i] == ' ' || line[i] == '\t') { ++i; continue; }
        const bool quoted = line[i] == '"';
        const size_t begin = i + (quoted ? 1 : 0);
        const size_t end = std::min(quoted ? line.find('"', begin) : line.find_first_of(" \t", begin), line.size());
        words.push_back(line.substr(begin, end - begin));
        i = end + (quoted ? 1 : 0);
    }
    return words;
}

bool number_of(const std::string& word, uint64_t* out) {
    if (word.empty() || word.size() > 18) return false;
    uint64_t v = 0;
    for (const char c : word) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + uint64_t(c - '0');
    }
    *out = v;
    return true;
}

bool time_of(const std::string& word, uint32_t* frames) {
    const size_t first = word.find(':'), second = first == std::string::npos ? first : word.find(':', first + 1);
    uint64_t m = 0, s = 0, f = 0;
    if (second == std::string::npos || !number_of(word.substr(0, first), &m) || !number_of(word.substr(first + 1, second - first - 1), &s) || !number_of(word.substr(second + 1), &f)) return false;
    if (m > 999 || s > 59 || f > 74) return false;
    *frames = uint32_t((m * 60 + s) * 75 + f);
    return true;
}

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; });
    return text;
}

}  // namespace nue::legacy::dreamcast
