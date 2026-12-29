// The name of a type as Microsoft's compiler writes it for type_info, made readable for a message (unwind_msvc.hpp): ".PEAVBase@@" is Base *. After the rules
// that the compiler's names show: https://learn.microsoft.com/cpp/build/reference/decorated-names has what is documented of them. Classes, templates,
// pointers, references, arrays of numbers and functions are understood; a name with anything else in it (a type inside a function, a member pointer) stays as
// it is.
#include "unwind_msvc.hpp"

#include <algorithm>
#include <string_view>

namespace nue::legacy::x64::msvc {
namespace {

class Reader {
public:
    explicit Reader(std::string_view text) : left_(text) {}

    std::string whole() {
        std::string name = type();
        return good_ && left_.empty() ? name : std::string();
    }

private:
    char peek() const { return left_.empty() ? '\0' : left_.front(); }
    char take() {
        if (left_.empty()) { good_ = false; return '\0'; }
        const char c = left_.front();
        left_.remove_prefix(1);
        return c;
    }
    bool skip(std::string_view text) {
        if (left_.substr(0, text.size()) != text) return false;
        left_.remove_prefix(text.size());
        return true;
    }
    std::string unknown() { good_ = false; return {}; }
    static std::string back_to(const std::vector<std::string>& list, char which) {
        const size_t i = size_t(which - '0');
        return i < list.size() ? list[i] : std::string();
    }
    static bool digit(char c) { return c >= '0' && c <= '9'; }

    // A letter for const and volatile, in front of what a pointer leads to and behind `?`.
    std::string qualifiers() {
        switch (take()) {
        case 'A': return {};
        case 'B': return "const ";
        case 'C': return "volatile ";
        case 'D': return "const volatile ";
        default: return unknown();
        }
    }

    // One part of a name, up to its `@`.
    std::string part() {
        if (digit(peek())) {
            std::string known = back_to(names_, take());
            return known.empty() ? unknown() : known;
        }
        if (skip("?$")) {                            // a template: numbers inside it count from its own first name
            Reader inside(left_);
            inside.depth_ = depth_ + 1;
            if (inside.depth_ > kDeepest) return unknown();
            std::string name = inside.part();
            name += inside.template_arguments();
            left_ = inside.left_;
            good_ = good_ && inside.good_;
            return remember(names_, std::move(name));
        }
        const bool nameless = skip("?A");            // an unnamed namespace: the rest is a number of the file
        if (peek() == '?') return unknown();
        const size_t end = left_.find('@');
        if (end == std::string_view::npos || (!end && !nameless)) return unknown();
        std::string name(nameless ? std::string_view("(anonymous)") : left_.substr(0, end));
        left_.remove_prefix(end + 1);
        return remember(names_, std::move(name));
    }
    std::string name() {                             // from the inside out, up to a second `@`
        std::string all = part();
        while (good_ && !skip("@")) all = part() + "::" + all;
        return all;
    }
    static std::string remember(std::vector<std::string>& list, std::string text) {
        if (list.size() < 10 && std::find(list.begin(), list.end(), text) == list.end()) list.push_back(text);
        return text;
    }

    std::string number() {
        const std::string sign = skip("?") ? "-" : "";
        if (digit(peek())) return sign + std::to_string(take() - '0' + 1);
        uint64_t value = 0;
        for (char c = take(); c != '@'; c = take()) {
            if (c < 'A' || c > 'P') return unknown();
            value = value << 4 | uint64_t(c - 'A');
        }
        return sign + std::to_string(value);
    }
    std::string template_arguments() {
        std::string all;
        while (good_ && !skip("@")) {
            if (skip("$$V") || skip("$$Z") || skip("$S")) continue;                            // an empty pack, a separator
            all += (all.empty() ? "" : ", ") + (skip("$0") ? number() : argument());
        }
        return "<" + all + ">";
    }
    // A type in a list; those of more than one letter are remembered, and a digit repeats one.
    std::string argument() {
        if (digit(peek())) {
            std::string known = back_to(types_, take());
            return known.empty() ? unknown() : known;
        }
        const size_t before = left_.size();
        std::string text = type();
        return before - left_.size() > 1 && types_.size() < 10 ? types_.emplace_back(std::move(text)) : text;
    }

    std::string function(std::string_view sign) {    // behind the 6: how it is called, what it returns, what it takes
        const char convention = take();
        if (!((convention >= 'A' && convention <= 'J') || convention == 'Q')) return unknown();
        std::string result = type(), all;
        if (skip("X")) all = "void";
        else while (good_ && !skip("@")) {
            if (skip("Z")) { all += all.empty() ? "..." : ", ..."; break; }
            all += (all.empty() ? "" : ", ") + argument();
        }
        if (!skip("Z") && !skip("_E")) return unknown();
        return result + " (" + std::string(sign.substr(1)) + ")(" + all + ")";
    }
    std::string pointer(std::string_view sign) {
        while (skip("E") || skip("I") || skip("F")) {}                                         // 64 bits, __restrict, __unaligned
        if (skip("$A")) sign = sign == " *" ? " ^" : " %";                                     // a handle of the Windows Runtime
        if (skip("6")) return function(sign);
        const std::string about = qualifiers();
        return about + type() + std::string(sign);
    }

    std::string type() {
        if (++depth_ > kDeepest) return unknown();
        std::string text = type_inside();
        --depth_;
        return text;
    }
    std::string type_inside() {
        switch (take()) {
        case '?': { const std::string about = qualifiers(); return about + type(); }
        case 'A': return pointer(" &");
        case 'B': return pointer(" & volatile");
        case 'P': return pointer(" *");
        case 'Q': return pointer(" * const");
        case 'R': return pointer(" * volatile");
        case 'S': return pointer(" * const volatile");
        case 'T': case 'U': case 'V': return name();
        case 'W': return digit(take()) ? name() : unknown();
        case 'C': return "signed char";
        case 'D': return "char";
        case 'E': return "unsigned char";
        case 'F': return "short";
        case 'G': return "unsigned short";
        case 'H': return "int";
        case 'I': return "unsigned int";
        case 'J': return "long";
        case 'K': return "unsigned long";
        case 'M': return "float";
        case 'N': return "double";
        case 'O': return "long double";
        case 'X': return "void";
        case '_':
            switch (take()) {
            case 'D': return "__int8";
            case 'E': return "unsigned __int8";
            case 'F': return "__int16";
            case 'G': return "unsigned __int16";
            case 'H': return "__int32";
            case 'I': return "unsigned __int32";
            case 'J': return "__int64";
            case 'K': return "unsigned __int64";
            case 'L': return "__int128";
            case 'M': return "unsigned __int128";
            case 'N': return "bool";
            case 'Q': return "char8_t";
            case 'S': return "char16_t";
            case 'U': return "char32_t";
            case 'W': return "wchar_t";
            default: return unknown();
            }
        case '$':
            if (skip("$T")) return "std::nullptr_t";
            if (skip("$Q")) return pointer(" &&");
            if (skip("$C")) { const std::string about = qualifiers(); return about + type(); }
            return unknown();
        default: return unknown();
        }
    }

    static constexpr int kDeepest = 64;              // a name that goes on for ever is damaged
    std::string_view left_;
    std::vector<std::string> names_, types_;
    int depth_ = 0;
    bool good_ = true;
};

}  // namespace

std::string readable_type(const char* decorated) {
    const std::string_view text(decorated ? decorated : "");
    std::string name = text.substr(0, 1) == "." ? Reader(text.substr(1)).whole() : std::string();
    return name.empty() ? std::string(text) : name;
}

}  // namespace nue::legacy::x64::msvc
