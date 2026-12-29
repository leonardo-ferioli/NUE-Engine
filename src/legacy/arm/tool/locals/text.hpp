// The generated text of a function as words and signs, with the places where they stand. The emitters write a small part of C++ (README.md in this folder); this reads it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::arm::tool::locals {

struct Token {
    enum Kind : uint8_t { Word, Number, Sign, Quote } kind;
    uint32_t at, end;                                   // where in the text
};

class Text {
public:
    explicit Text(std::string_view text) : text_(text) {}
    // False when brackets do not close, or for a character that no emitter writes. `why` says which.
    bool read(std::string* why);

    size_t size() const { return tokens_.size(); }
    const Token& token(size_t i) const { return tokens_[i]; }
    std::string_view operator[](size_t i) const { return i < tokens_.size() ? text_.substr(tokens_[i].at, tokens_[i].end - tokens_[i].at) : std::string_view(); }
    bool word(size_t i) const { return i < tokens_.size() && tokens_[i].kind == Token::Word; }
    size_t closing(size_t i) const { return partner_[i]; }          // of ( [ {: the token that closes it; of ) ] }: the one that opens it
    std::string_view text() const { return text_; }

private:
    std::string_view text_;
    std::vector<Token> tokens_;
    std::vector<uint32_t> partner_;
};

}  // namespace nue::legacy::arm::tool::locals
