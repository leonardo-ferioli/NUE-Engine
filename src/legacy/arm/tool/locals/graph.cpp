#include "tool/locals/graph.hpp"

#include <algorithm>
#include <unordered_map>

namespace nue::legacy::arm::tool::locals {
namespace {
using Ends = std::vector<uint32_t>;             // the nodes behind which the text goes on with the next statement

class Reader {
public:
    Reader(const Text& text, Graph& graph) : t_(text), g_(graph) {}
    std::string why;

    bool function(std::string_view macro) {
        // A32_FUNC(name) {
        if (t_[0] != macro || t_[1] != "(") return fail("no " + std::string(macro) + " at the start");
        at_ = t_.closing(1) + 1;
        if (t_[at_] != "{") return fail("no body");
        const size_t end = t_.closing(at_);
        if (end + 1 != t_.size()) return fail("text behind the function");
        Ends ends = {add(Node::Place, at_, at_ + 1)};
        ++at_;
        while (at_ < end) if (!statement(ends, false)) return false;
        for (const auto& [node, label] : gotos_) {
            const auto to = labels_.find(label);
            if (to == labels_.end()) return fail("goto " + std::string(label) + ", which is nowhere");
            g_.nodes[node].next.push_back(to->second);
        }
        g_.labels = labels_.size();
        loops();
        return true;
    }

private:
    struct Around { Ends breaks; Ends again; bool loop; };      // what break and continue mean here

    bool fail(std::string what) {
        if (why.empty()) why = std::move(what);
        return false;
    }
    uint32_t add(Node::Kind kind, size_t first, size_t last, bool bare = false) {
        Node n;
        n.kind = kind;
        n.bare = bare;
        n.first = uint32_t(first);
        n.last = uint32_t(last);
        g_.nodes.push_back(std::move(n));
        return uint32_t(g_.nodes.size() - 1);
    }
    void lead(const Ends& ends, uint32_t to) { for (const uint32_t e : ends) g_.nodes[e].next.push_back(to); }
    static void join(Ends& to, const Ends& more) { to.insert(to.end(), more.begin(), more.end()); }
    // The semicolon that ends the statement at `from`. Brackets of an initializer are passed over.
    size_t semicolon(size_t from) const {
        size_t i = from;
        while (i < t_.size() && t_[i] != ";") {
            const std::string_view s = t_[i];
            if (s == ")" || s == "}" || s == "]") return t_.size();
            i = s == "(" || s == "{" || s == "[" ? t_.closing(i) + 1 : i + 1;
        }
        return i;
    }
    void attributes() { while (t_[at_] == "[" && t_[at_ + 1] == "[") at_ = t_.closing(at_) + 1; }

    bool block(Ends& ends) {                                    // at_ is at its brace
        const size_t end = t_.closing(at_);
        ++at_;
        while (at_ < end) if (!statement(ends, false)) return false;
        at_ = end + 1;
        return true;
    }

    bool statement(Ends& ends, bool bare) {
        const std::string_view s = t_[at_];
        if (s == "{") return block(ends);
        if (s == ";") { ++at_; return true; }
        if (s == "if") return condition(ends, bare);
        if (s == "switch" || s == "A64_SWITCH") return choice(ends, bare);
        if (s == "for") return loop(ends, bare);
        if (s == "try") return attempt(ends);
        if (s == "case" || s == "default") {
            if (around_.empty() || around_.back().loop) return fail("a case outside of a switch");
            size_t i = at_;
            while (i < t_.size() && t_[i] != ":") ++i;
            const uint32_t n = add(Node::Place, at_, i + 1);
            lead(ends, n);
            lead(around_.back().again, n);
            if (s == "default") around_.back().again.clear();
            ends = {n};
            at_ = i + 1;
            return true;
        }
        for (const std::string_view other : {"while", "do", "else", "catch", "asm"}) if (s == other) return fail(std::string(s) + " where no emitter writes it");
        if (t_.word(at_) && t_[at_ + 1] == ":") {
            if (bare) return fail("a label without braces around it");
            const uint32_t n = add(Node::Place, at_, at_ + 2);
            lead(ends, n);
            if (!labels_.emplace(s, n).second) return fail("two labels " + std::string(s));
            ends = {n};
            at_ += 2;
            return true;
        }
        const size_t end = semicolon(at_);
        if (end >= t_.size()) return fail("a statement without an end: " + std::string(s));
        const uint32_t n = add(Node::Statement, at_, end + 1, bare);
        lead(ends, n);
        ends = {n};
        if (s == "goto") {
            if (!t_.word(at_ + 1) || end != at_ + 2) return fail("a goto that is not to a label");
            gotos_.emplace_back(n, t_[at_ + 1]);
            ends.clear();
        } else if (s == "return" || s == "throw") ends.clear();
        else if (s == "break" || s == "continue") {
            size_t k = around_.size();
            while (k && s == "continue" && !around_[k - 1].loop) --k;
            if (!k) return fail(std::string(s) + " outside of a loop");
            if (s == "break") around_[k - 1].breaks.push_back(n);
            else continues_.push_back({n, k - 1});
            ends.clear();
        }
        at_ = end + 1;
        return true;
    }
    bool condition(Ends& ends, bool bare) {
        const size_t from = at_;
        if (t_[at_ + 1] != "(") return fail("an if of another kind");
        const size_t close = t_.closing(at_ + 1);
        const uint32_t n = add(Node::Head, at_ + 2, close, bare);
        lead(ends, n);
        at_ = close + 1;
        attributes();
        Ends yes = {n}, no = {n};
        if (!statement(yes, true)) return false;
        if (t_[at_] == "else") {
            ++at_;
            if (!statement(no, true)) return false;
        }
        whole(n, from);
        ends = std::move(yes);
        join(ends, no);
        return true;
    }
    bool choice(Ends& ends, bool bare) {
        const size_t from = at_;
        if (t_[at_ + 1] != "(") return fail("a switch without a value");
        const size_t close = t_.closing(at_ + 1);
        const uint32_t n = add(Node::Head, t_[at_] == "A64_SWITCH" ? at_ : at_ + 2, close, bare);
        lead(ends, n);
        at_ = close + 1;
        if (t_[at_] != "{") return fail("a switch without braces");
        around_.push_back({{}, {n}, false});                    // `again`: where the cases come from, until there is a default
        Ends inside;
        if (!block(inside)) return false;
        ends = std::move(inside);
        join(ends, around_.back().breaks);
        join(ends, around_.back().again);
        around_.pop_back();
        whole(n, from);
        return true;
    }
    bool loop(Ends& ends, bool bare) {
        const size_t from = at_;
        if (t_[at_ + 1] != "(") return fail("a for of another kind");
        const size_t close = t_.closing(at_ + 1), first = semicolon(at_ + 2), second = first < close ? semicolon(first + 1) : close;
        if (second >= close) return fail("a for of another kind");
        const uint32_t n = add(Node::Head, at_ + 2, first, bare), test = add(Node::Fixed, first + 1, second), step = add(Node::Fixed, second + 1, close);
        lead(ends, n);
        lead({n}, test);
        lead({step}, test);
        at_ = close + 1;
        around_.push_back({{}, {}, true});
        const size_t level = around_.size() - 1;
        Ends inside = {test};
        if (!statement(inside, true)) return false;
        lead(inside, step);
        for (const auto& [node, where] : continues_) if (where == level) g_.nodes[node].next.push_back(step);
        std::erase_if(continues_, [&](const auto& c) { return c.second == level; });
        ends = std::move(around_.back().breaks);
        around_.pop_back();
        if (second != first + 1) ends.push_back(test);
        whole(n, from);
        return true;
    }
    bool attempt(Ends& ends) {
        ++at_;
        if (t_[at_] != "{") return fail("a try without braces");
        if (!block(ends)) return false;
        if (t_[at_] != "catch" || t_[at_ + 1] != "(") return fail("a try without a catch");
        at_ = t_.closing(at_ + 1) + 1;
        if (t_[at_] != "{") return fail("a catch without braces");
        Ends landed = {add(Node::Landing, at_, at_ + 1)};
        if (!block(landed)) return false;
        if (t_[at_] == "catch") return fail("a second catch");
        join(ends, landed);
        return true;
    }
    void whole(uint32_t node, size_t from) {
        g_.nodes[node].outer_first = uint32_t(from);
        g_.nodes[node].outer_last = uint32_t(at_);
    }

    // A loop is what lies between a place and the last statement that goes back to it.
    void loops() {
        const size_t n = g_.nodes.size();
        std::vector<uint32_t> last(n, 0);
        std::vector<int32_t> change(n + 1, 0);
        for (uint32_t i = 0; i < n; ++i) for (const uint32_t to : g_.nodes[i].next) if (to <= i) last[to] = std::max(last[to], i + 1);
        for (uint32_t i = 0; i < n; ++i) if (last[i]) { ++change[i]; --change[last[i]]; }
        int32_t depth = 0;
        for (uint32_t i = 0; i < n; ++i) { depth += change[i]; g_.nodes[i].depth = uint32_t(depth); }
    }

    const Text& t_;
    Graph& g_;
    size_t at_ = 0;
    std::vector<Around> around_;
    std::unordered_map<std::string_view, uint32_t> labels_;
    std::vector<std::pair<uint32_t, std::string_view>> gotos_;
    std::vector<std::pair<uint32_t, size_t>> continues_;
};
}  // namespace

bool read_graph(const Text& text, std::string_view function, Graph& graph, std::string* why) {
    graph = {};
    Reader r(text, graph);
    if (r.function(function)) return true;
    if (why) *why = r.why;
    return false;
}

}  // namespace nue::legacy::arm::tool::locals
