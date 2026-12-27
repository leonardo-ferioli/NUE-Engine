#include "passes/body.hpp"

#include <algorithm>

namespace nue::legacy::ppc::tool::passes {
namespace {

struct Open {
    uint32_t line = 0, node = 0;
    char kind = ' ';                    // '{' the function, 'i' if, 's' switch, 'l' lambda, ' ' any other block
    std::vector<uint32_t> cases;
};

class Parser {
public:
    Parser(const Reader& reader, const Names& names, Body& body) : reader_(reader), names_(names), b_(body) {}
    void run();

private:
    void strange(const std::string& what) { if (b_.why.empty()) b_.why = what; }
    void one_line(uint32_t n);
    char kind(std::string_view s, uint32_t n) const {
        return n == 0 ? '{' : s.starts_with("if (") ? 'i' : s.starts_with("switch (") ? 's' : s.find("[&](") != std::string_view::npos ? 'l' : ' ';
    }
    void take(const Line& line, Node& node);

    const Reader& reader_;
    const Names& names_;
    Body& b_;
    std::vector<Open> open_;
    std::unordered_map<std::string_view, uint32_t> labels_;
    std::vector<std::pair<uint32_t, std::string_view>> jumps_;
    std::vector<uint32_t> false_edges_; // ifs whose block ended on this line
    bool fresh_ = true, ended_ = false;
};

void Parser::take(const Line& line, Node& node) {
    b_.named |= line.named;
    b_.def |= line.def | line.gives;
    const Regs home = line.home - node.use;
    node.home |= home - node.kill;
    node.use |= (line.use - home) - node.kill;
    node.home = node.home - node.use;
    node.def |= line.def;
    node.kill |= line.kill;
    if (line.does != Does::Nothing) {
        node.does = line.does;
        node.needs = line.needs;
        node.gives = line.gives;
    }
    if (line.leaves) node.next = false;
    b_.changes_mode = b_.changes_mode || line.does == Does::Mode;
    b_.unknown = b_.unknown || line.does == Does::CallUnknown || line.does == Does::TailUnknown || line.does == Does::Syscall;
    if (line.does == Does::Call || line.does == Does::Tail) {
        const auto callee = names_.find(line.callee);
        if (callee == names_.end()) return strange("a call of " + std::string(line.callee));
        node.callee = callee->second;
        b_.callees.push_back(callee->second);
    }
}

void Parser::one_line(uint32_t n) {
    const std::string clean = blanked(b_.line(n));
    std::string_view s = stripped(clean);
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.remove_suffix(1);
    if (s.empty()) return;
    const bool maybe = std::any_of(open_.begin(), open_.end(), [](const Open& o) { return o.kind == 'l'; });
    const Line line = reader_.read(s, maybe);
    if (!line.strange.empty()) strange(line.strange);
    if (s.starts_with("} else") || s.starts_with("else") || s.starts_with("do {") || ((s.starts_with("for (") || s.starts_with("while (")) && s.ends_with('{'))) strange("a loop or an else of C++");

    // Blocks that end here, and begin here.
    bool switch_ends = false;
    size_t opened = 0;                  // of the blocks of open_, how many this line began
    for (const char c : s) {
        if (c == '{') {
            open_.push_back({n, 0, opened == 0 ? kind(s, n) : ' ', {}});
            ++opened;
        } else if (c == '}') {
            if (open_.empty()) return strange("a brace too many");
            const Open o = std::move(open_.back());
            open_.pop_back();
            if (o.line == n) { --opened; continue; }
            if (o.kind == 'i') false_edges_.push_back(o.node);
            if (o.kind == 's') { switch_ends = true; b_.nodes[o.node].to = o.cases; }
            ended_ = ended_ || o.kind == '{';
        }
    }
    const bool in_switch = s.starts_with("case ") || s.starts_with("default:");
    const bool alone = line.does != Does::Nothing || ended_ || n == 0;
    if (fresh_ || alone || !line.label.empty() || in_switch || switch_ends || !false_edges_.empty()) {
        b_.nodes.emplace_back();
        b_.nodes.back().first = n;
        fresh_ = false;
    }
    const uint32_t index = uint32_t(b_.nodes.size() - 1);
    Node& node = b_.nodes.back();
    node.last = n + 1;
    take(line, node);
    for (const uint32_t from : false_edges_) b_.nodes[from].to.push_back(index);
    false_edges_.clear();
    if (!line.label.empty()) {          // the name as it stands in the function's own text, which outlives this line
        const std::string_view whole = b_.line(n);
        labels_.emplace(whole.substr(whole.find(line.label), line.label.size()), index);
    }
    if (!line.jump.empty()) {
        const std::string_view whole = b_.line(n);
        jumps_.emplace_back(index, whole.substr(whole.find(line.jump), line.jump.size()));
    }
    if (in_switch) {
        const auto inner = std::find_if(open_.rbegin(), open_.rend(), [](const Open& o) { return o.kind == 's'; });
        if (inner == open_.rend()) strange("a case without a switch");
        else inner->cases.push_back(index);
    }
    for (size_t k = open_.size() - opened; k < open_.size(); ++k) {
        open_[k].node = index;
        if (open_[k].kind == 's') node.next = false;
        if (open_[k].kind != ' ' && open_[k].kind != 'l') fresh_ = true;
    }
    if (ended_) { node.does = Does::Return; node.next = false; }        // the end of the function, if anybody comes here
    if (alone || !node.next || !line.jump.empty()) fresh_ = true;
}

void Parser::run() {
    const std::string& text = *b_.text;
    b_.lines.clear();
    b_.nodes.clear();
    b_.callees.clear();
    b_.named = b_.def = {};
    b_.unknown = b_.changes_mode = false;
    for (size_t at = 0; at < text.size();) {
        b_.lines.push_back(uint32_t(at));
        const size_t end = text.find('\n', at);
        at = end == std::string::npos ? text.size() : end + 1;
    }
    b_.lines.push_back(uint32_t(text.size()));
    for (uint32_t n = 0; n + 1 < b_.lines.size() && !ended_; ++n) one_line(n);
    if (!ended_) strange("no end");
    for (const auto& [node, label] : jumps_) {
        const auto to = labels_.find(label);
        if (to == labels_.end()) strange("a jump to " + std::string(label));
        else b_.nodes[node].to.push_back(to->second);
    }
    std::sort(b_.callees.begin(), b_.callees.end());
    b_.callees.erase(std::unique(b_.callees.begin(), b_.callees.end()), b_.callees.end());
}

// A register of an argument that is stored after a call holds what somebody put there, and not perhaps an argument that nobody gave.
void settle_homes(Body& b) {
    std::vector<bool> reached(b.nodes.size(), false);
    std::vector<uint32_t> work;
    const auto follow = [&](uint32_t n) {
        const auto go = [&](uint32_t to) { if (to < b.nodes.size() && !reached[to]) { reached[to] = true; work.push_back(to); } };
        if (b.nodes[n].next) go(n + 1);
        for (const uint32_t to : b.nodes[n].to) go(to);
    };
    for (uint32_t n = 0; n < b.nodes.size(); ++n) if (b.nodes[n].does == Does::Call || b.nodes[n].does == Does::CallUnknown || b.nodes[n].does == Does::Syscall) follow(n);
    while (!work.empty()) { const uint32_t n = work.back(); work.pop_back(); follow(n); }
    for (uint32_t n = 0; n < b.nodes.size(); ++n) if (reached[n]) { b.nodes[n].use |= b.nodes[n].home; b.nodes[n].home = {}; }
}
}  // namespace

void read_body(const Reader& reader, const Names& names, Body& body) {
    body.why.clear();
    Parser(reader, names, body).run();
    if (body.function->flat) body.why = "flat";
    else if (body.function->saves) body.why = "calls a function that returns twice";
    body.in_context = !body.why.empty();
    if (!body.in_context) settle_homes(body);
}

}  // namespace nue::legacy::ppc::tool::passes
