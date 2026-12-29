#include "tool/locals/scan.hpp"

#include <charconv>

namespace nue::legacy::arm::tool::locals {
namespace {

class Scanner {
public:
    Scanner(const Machine& machine, const Text& text, const Node& node, Facts& facts) : m_(machine), t_(text), n_(node), f_(facts) {}
    std::string why;

    bool run() {
        for (size_t i = n_.first; i < n_.last; ++i) {
            const std::string_view s = t_[i];
            if (s == "(") { open_.push_back(i); continue; }
            if (s == ")") { if (!open_.empty()) open_.pop_back(); continue; }
            if (!t_.word(i) || (i && (t_[i - 1] == "." || t_[i - 1] == "->"))) continue;
            if (s != "c") {
                if (!word(i, s)) return false;
            } else if (t_[i + 1] == ".") {
                const Place p = m_.place(t_, i);
                if (p.kind == Place::Unknown) return fail("c." + std::string(t_[i + 2]));
                if (p.kind == Place::Register && !name(i, p)) return false;
                i += p.tokens - 1;
            } else if (!context(i)) return false;
        }
        return agrees();
    }

private:
    bool fail(std::string what) { why = std::move(what); return false; }

    // The parenthesis behind a name and its template arguments; 0: there is none.
    size_t arguments_of(size_t name) const {
        size_t i = name + 1;
        if (t_[i] == "<") {
            int32_t depth = 0;
            for (; i < n_.last; ++i) {
                const std::string_view s = t_[i];
                depth += s == "<" ? 1 : s == ">" ? -1 : s == ">>" ? -2 : 0;
                if (depth <= 0) break;
            }
            ++i;
        }
        return t_[i] == "(" ? i : 0;
    }
    // The name that the parenthesis belongs to.
    size_t callee_of(size_t paren) const {
        size_t i = paren;
        if (i == 0) return 0;
        --i;
        if (t_[i] == ">" || t_[i] == ">>") {
            int32_t depth = 0;
            for (; i > n_.first; --i) {
                const std::string_view s = t_[i];
                depth += s == ">" ? 1 : s == ">>" ? 2 : s == "<" ? -1 : 0;
                if (depth <= 0) break;
            }
            if (i) --i;
        }
        return i;
    }
    std::vector<std::pair<uint32_t, uint32_t>> split(size_t paren) const {
        std::vector<std::pair<uint32_t, uint32_t>> list;
        const size_t end = t_.closing(paren);
        size_t from = paren + 1;
        for (size_t i = from; i <= end; ++i) {
            const std::string_view s = t_[i];
            if (s == "," || i == end) { list.emplace_back(uint32_t(from), uint32_t(i)); from = i + 1; }
            else if (s == "(" || s == "{" || s == "[") i = t_.closing(i);
        }
        return list;
    }

    // A macro or a function. One that is not in the list and is not given the context cannot touch it, unless it is a macro of the headers.
    bool word(size_t i, std::string_view s) {
        f_.rounds = f_.rounds || m_.rounds(s);
        const Word* const w = m_.word(s);
        if (!w) return !(s.starts_with("A32_") || s.starts_with("A64_")) || fail(std::string(s));
        f_.sees |= w->sees;
        f_.changes |= w->changes;
        f_.reads |= w->reads;
        f_.writes |= w->writes;
        f_.defines |= w->writes;
        f_.leaves = f_.leaves || w->leaves;
        f_.rare = f_.rare || w->rare;
        const size_t paren = arguments_of(i);
        if (w->poll) {
            if (!paren || i != n_.first || t_.closing(paren) + 2 != n_.last) return fail(std::string(s) + " inside of something");
            f_.poll = true;
            f_.arguments = split(paren);
        }
        if (w->changes.any()) {
            ++changing_;
            if (paren) inside_.emplace_back(paren, t_.closing(paren));
            busy_.push_back(i);
        }
        if ((w->reads | w->writes).any()) touching_ = true;
        if (w->memory != Word::None) {
            busy_.push_back(i);
            if (!paren) return fail(std::string(s) + " without an address");
            if (w->memory == Word::Aligned || m_.ways().pages) access(paren, w->memory);
        }
        return true;
    }
    void access(size_t paren, Word::Memory kind) {
        Access a;
        a.kind = kind;
        a.arguments = split(paren);
        const auto [first, last] = a.arguments.front();
        // `a`, `a + 4`
        if (t_.word(first) && t_[first] != "c" && (last == first + 1 || (last == first + 3 && t_[first + 1] == "+"))) {
            const std::string_view number = last == first + 3 ? t_[first + 2] : std::string_view("0");
            const bool hex = number.starts_with("0x");
            const std::string_view digits = hex ? number.substr(2) : number;
            const auto [end, code] = std::from_chars(digits.data(), digits.data() + digits.size(), a.offset, hex ? 16 : 10);
            const std::string_view rest(end, size_t(digits.data() + digits.size() - end));
            if (code == std::errc() && (rest.empty() || rest == "u")) a.base = t_[first];
        }
        f_.accesses.push_back(std::move(a));
    }

    // c.r[3], with or without something that is done to it.
    bool name(size_t i, const Place& p) {
        const size_t behind = i + p.tokens;
        const std::string_view next = t_[behind], before = i ? t_[i - 1] : std::string_view();
        const bool start = n_.kind == Node::Statement && i == n_.first, assigned = next == "=";
        const bool worked = next == "+=" || next == "-=" || next == "*=" || next == "&=" || next == "|=" || next == "^=" || next == "<<=" || next == ">>=" || next == "++" || next == "--" ||
                            next == "/=" || next == "%=" || before == "++" || before == "--";
        const bool handed = m_.reference(p.number) && !open_.empty() && (next == "," || next == ")") && (before == "," || before == "(");
        if (before == "&" && (i < 2 || t_[i - 2] == "(" || t_[i - 2] == "," || t_[i - 2] == "=" || t_[i - 2] == "return")) return fail("the address of a register");
        const std::string_view around = m_.around_value(p.number);
        if (assigned || worked || handed) {
            if (!p.written || (!around.empty() && !(assigned && start))) return fail("a register written in the middle of a statement");
            f_.writes.set(p.number);
            if (assigned && start) f_.defines.set(p.number);
        }
        if (!(assigned && start)) {
            f_.reads.set(p.number);
            reads_.push_back(i);
        }
        f_.edits.push_back({t_.token(i).at, t_.token(behind - 1).end, p.number, assigned && !p.target.empty() ? p.target : p.local});
        if (assigned && !around.empty()) {
            f_.edits.push_back({t_.token(behind).end, t_.token(behind).end, p.number, " " + std::string(around) + "("});
            f_.edits.push_back({t_.token(n_.last - 1).at, t_.token(n_.last - 1).at, p.number, ")"});
        }
        return true;
    }

    // The bare `c`: who is it given to?
    bool context(size_t i) {
        const size_t callee = open_.empty() ? 0 : callee_of(open_.back());
        if (!callee || !t_.word(callee)) return fail("the context itself");
        const std::string_view s = t_[callee];
        const Word* const w = m_.word(s);
        if (!w) return fail("the context, given to " + std::string(s));
        const Set own = w->reads | w->writes;
        if (own.none()) return true;
        uint32_t reg = 0;
        while (!own.test(reg)) ++reg;                                   // a group is one register, so there is only this one
        f_.edits.push_back({t_.token(callee).at, t_.token(callee).end, reg, m_.local_word(s)});
        f_.edits.push_back({t_.token(i).at, t_.token(i).end, reg, m_.local_context()});
        return true;
    }

    // Whether the order inside of the statement is the one that stores before it and loads behind it need.
    bool agrees() {
        const bool shows = f_.sees.any() || f_.changes.any() || f_.leaves || !f_.accesses.empty();
        if (shows && ((f_.writes & ~f_.defines).any() || touching_)) return fail("a register written in a statement that others see");
        if (f_.changes.any() && !reads_.empty()) {
            if (changing_ != 1) return fail("two words that change registers, and a register between them");
            for (const size_t r : reads_) if (inside_.empty() || r < inside_[0].first || r > inside_[0].second) return fail("a register beside a word that changes it");
        }
        if (n_.kind != Node::Statement && (f_.changes.any() || f_.poll || f_.leaves)) return fail("a condition that changes registers");
        if (n_.kind == Node::Fixed && shows) return fail("a loop that others see");
        for (const Access& a : f_.accesses) {
            const auto [from, to] = a.arguments.front();
            for (const size_t b : busy_) if (b >= from && b < to) return fail("an address that comes from a device");
            for (size_t k = n_.first; k + 1 < from; ++k) {
                if (!t_.word(k) || t_[k + 1] != "=" || (k && t_[k - 1] == ".")) continue;
                for (size_t j = from; j < to; ++j) if (t_[j] == t_[k]) return fail("an address that the statement itself declares");
            }
        }
        return true;
    }

    const Machine& m_;
    const Text& t_;
    const Node& n_;
    Facts& f_;
    std::vector<size_t> open_;                          // parentheses around the token
    std::vector<size_t> reads_;                         // tokens of registers that are read
    std::vector<size_t> busy_;                          // words that change registers or go to memory
    std::vector<std::pair<size_t, size_t>> inside_;     // the arguments of words that change registers
    uint32_t changing_ = 0;
    bool touching_ = false;
};
}  // namespace

bool scan(const Machine& machine, const Text& text, const Node& node, Facts& facts, std::string* why) {
    if (node.kind == Node::Place || node.kind == Node::Landing) return true;
    const std::string_view first = text[node.first];
    if (node.kind == Node::Statement && (first == "goto" || first == "break" || first == "continue")) return true;
    Scanner s(machine, text, node, facts);
    if (s.run()) return true;
    if (why) *why = s.why;
    return false;
}

}  // namespace nue::legacy::arm::tool::locals
