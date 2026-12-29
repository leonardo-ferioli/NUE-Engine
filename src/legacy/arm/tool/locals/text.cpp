#include "tool/locals/text.hpp"

namespace nue::legacy::arm::tool::locals {
namespace {
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool digit(char c) { return c >= '0' && c <= '9'; }

// The signs of more than one character, longest first.
constexpr std::string_view kSigns[] = {"<<=", ">>=", "...", "->", "::", "&&", "||", "==", "!=", "<=", ">=", "<<", ">>", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "++", "--"};
constexpr std::string_view kSingle = "()[]{}<>;:,.+-*/%&|^~!?=";
}  // namespace

bool Text::read(std::string* why) {
    const auto fail = [&](std::string what) { if (why) *why = std::move(what); return false; };
    std::vector<uint32_t> open;
    const size_t n = text_.size();
    for (size_t i = 0; i < n;) {
        const char c = text_[i];
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') { ++i; continue; }
        if (c == '/' && i + 1 < n && text_[i + 1] == '/') {
            while (i < n && text_[i] != '\n') ++i;
            continue;
        }
        const size_t from = i;
        Token::Kind kind = Token::Sign;
        if (letter(c)) {
            kind = Token::Word;
            while (i < n && (letter(text_[i]) || digit(text_[i]))) ++i;
        } else if (digit(c)) {
            kind = Token::Number;
            while (i < n && (letter(text_[i]) || digit(text_[i]) || text_[i] == '.' || text_[i] == '\'')) ++i;
        } else if (c == '"') {
            kind = Token::Quote;
            for (++i; i < n && text_[i] != '"'; ++i) if (text_[i] == '\\') ++i;
            if (i >= n) return fail("a string without an end");
            ++i;
        } else {
            for (const std::string_view s : kSigns) if (text_.substr(i, s.size()) == s) { i += s.size(); break; }
            if (i == from) {
                if (kSingle.find(c) == std::string_view::npos) return fail(std::string("the character ") + c);
                ++i;
            }
        }
        const uint32_t index = uint32_t(tokens_.size());
        tokens_.push_back({kind, uint32_t(from), uint32_t(i)});
        partner_.push_back(index);
        if (kind != Token::Sign || i - from != 1) continue;
        if (c == '(' || c == '[' || c == '{') open.push_back(index);
        if (c == ')' || c == ']' || c == '}') {
            const char opens = c == ')' ? '(' : c == ']' ? '[' : '{';
            if (open.empty() || text_[tokens_[open.back()].at] != opens) return fail("a bracket that nothing opens");
            partner_[index] = open.back();
            partner_[open.back()] = index;
            open.pop_back();
        }
    }
    return open.empty() || fail("a bracket that nothing closes");
}

}  // namespace nue::legacy::arm::tool::locals
