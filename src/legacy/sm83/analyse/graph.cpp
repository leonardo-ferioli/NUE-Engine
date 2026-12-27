#include "analyse/graph.hpp"

#include <algorithm>

namespace nue::legacy::sm83::recomp {
namespace {

Level passed(Level from, Strength strength) {
    if (from == Level::unreached) return from;
    if (strength == Strength::guess) return Level::weak;
    return strength == Strength::assumed && from == Level::given ? Level::firm : from;
}

const Edge* edge(const Node& n, const Location& to) {
    for (const Edge& e : n.out) if (e.to == to) return &e;
    return nullptr;
}

void take_out(std::vector<Location>& list, const Location& what) { list.erase(std::remove(list.begin(), list.end(), what), list.end()); }

}  // namespace

Graph::Graph(const RomView& rom) {
    for (unsigned window = 0; window < 2; ++window) {
        covers_[window].resize(size_t(rom.banks()) * 0x4000);
        held_[window].resize(size_t(rom.banks()) * 0x4000);
    }
}

Node* Graph::find(const Location& where) { const auto i = nodes_.find(where); return i == nodes_.end() ? nullptr : &i->second; }
const Node* Graph::find(const Location& where) const { const auto i = nodes_.find(where); return i == nodes_.end() ? nullptr : &i->second; }

void Graph::root(const Location& where, Found how, Level level) {
    roots_.push_back({where, how, level});
    nodes_[where];
    raise(where, level);
}

bool Graph::link(const Location& from, const Edge& way) {
    if (cut_.count({from, way.to})) return false;
    Node& source = nodes_.at(from);
    for (Edge& e : source.out) {
        if (e.to != way.to) continue;
        e.next = e.next || way.next;
        if (way.strength < e.strength) {
            e.strength = way.strength;
            e.how = way.how;
            raise(way.to, passed(source.level, e.strength));
        }
        return true;
    }
    source.out.push_back(way);
    nodes_[way.to].in.push_back(from);
    raise(way.to, passed(source.level, way.strength));
    return true;
}

void Graph::unlink(const Location& from, const Location& to) {
    if (Node* n = find(from)) n->out.erase(std::remove_if(n->out.begin(), n->out.end(), [&](const Edge& e) { return e.to == to; }), n->out.end());
    if (Node* n = find(to)) take_out(n->in, from);
    changed_ = true;
}

void Graph::decode(const Location& where, const isa::Instruction& i, const Location& head) {
    Node& n = nodes_.at(where);
    n.instruction = i;
    n.decoded = true;
    n.head = head;
    cover(where, i.length, 1);
}

void Graph::points_to(const Location& where, const Location& constant) {
    Node& n = nodes_.at(where);
    if (n.points) return;
    n.points = true;
    n.constant = constant;
    ++constants_[constant];
}

void Graph::set_arguments(const Location& call, const Location& where, unsigned bytes) {
    Node& n = nodes_.at(call);
    if (n.argument_bytes) return;
    n.arguments = where;
    n.argument_bytes = bytes;
    hold(where, bytes, Held::arguments);
}

Location Graph::take_over(const Location& where) {
    Node* n = find(where);
    const Location old = n->head;
    if (old == where) return old;
    while (n && n->decoded && n->head == old) {
        n->head = where;
        const auto on = std::find_if(n->out.begin(), n->out.end(), [](const Edge& e) { return e.next; });
        if (on == n->out.end()) break;
        n = find(on->to);
    }
    return old;
}

bool Graph::refuses(const Location& where) {
    const auto i = refused_.find(where);
    if (i == refused_.end()) return false;
    const Node* n = find(where);
    if (!n || n->level <= Level::weak) return true;
    refused_.erase(i);                                             // refused as a guess. Something certain goes there now, and what it runs into is judged again
    return false;
}

void Graph::reject(const Location& bad) {
    std::vector<Location> open{bad};
    while (!open.empty()) {
        const Location at = open.back();
        open.pop_back();
        const Node* const n = find(at);
        if (!n) continue;
        const std::vector<Location> in = n->in;
        for (const Location& from : in) {
            const Node* const before = find(from);
            const Edge* const way = before ? edge(*before, at) : nullptr;
            if (!way) continue;
            const bool either = (before->instruction.flags & (isa::kConditional | isa::kCall)) != 0;
            const bool sure = way->strength == Strength::sure;
            if (!sure || before->level == Level::given || (before->level == Level::firm && either)) {
                if (sure) ran_into_.insert(from);
                cut(from, at);
            } else open.push_back(from);
        }
        refused_.insert(at);
        erase(at);
    }
    changed_ = true;
}

void Graph::drop(const Location& where) {
    const Node* const n = find(where);
    if (!n) return;
    const std::vector<Location> in = n->in;
    for (const Location& from : in) cut(from, where);
    erase(where);
    changed_ = true;
}

bool Graph::sweep() {
    if (!changed_) return false;
    changed_ = false;
    for (auto& [where, n] : nodes_) n.level = Level::unreached;
    for (const Root& r : roots_) raise(r.where, r.level);
    std::vector<Location> dead;
    for (const auto& [where, n] : nodes_) if (n.level == Level::unreached) dead.push_back(where);
    for (const Location& where : dead) erase(where);
    changed_ = false;                                              // nothing else can have lost its last way by that
    return true;
}

void Graph::hold(const Location& where, unsigned bytes, Held what) {
    for (unsigned n = 0; n < bytes && (where.address & 0x3FFFu) + n < 0x4000; ++n) {
        Held& h = held_[where.window][where.offset() + n];
        if (h != Held::given) h = what;
    }
}

void Graph::raise(const Location& where, Level level) {
    std::vector<std::pair<Location, Level>> open{{where, level}};
    while (!open.empty()) {
        const std::pair<Location, Level> next = open.back();
        open.pop_back();
        Node& n = nodes_.at(next.first);
        if (n.level >= next.second) continue;
        n.level = next.second;
        for (const Edge& e : n.out) open.push_back({e.to, passed(n.level, e.strength)});
    }
}

void Graph::cut(const Location& from, const Location& to) {
    cut_.insert({from, to});
    unlink(from, to);
}

void Graph::erase(const Location& where) {
    const auto found = nodes_.find(where);
    if (found == nodes_.end()) return;
    const Node n = std::move(found->second);
    nodes_.erase(found);
    for (const Edge& e : n.out) if (Node* to = find(e.to)) take_out(to->in, where);
    for (const Location& from : n.in) {
        Node* const before = find(from);
        if (before) before->out.erase(std::remove_if(before->out.begin(), before->out.end(), [&](const Edge& e) { return e.to == where; }), before->out.end());
    }
    if (n.decoded) cover(where, n.instruction.length, -1);
    if (n.argument_bytes) hold(n.arguments, n.argument_bytes, Held::nothing);
    if (n.points && --constants_[n.constant] == 0) constants_.erase(n.constant);
    roots_.erase(std::remove_if(roots_.begin(), roots_.end(), [&](const Root& r) { return r.where == where; }), roots_.end());
    erased_.push_back(where);
}

void Graph::cover(const Location& where, unsigned bytes, int by) {
    for (unsigned n = 0; n < bytes && (where.address & 0x3FFFu) + n < 0x4000; ++n) {
        uint8_t& c = covers_[where.window][where.offset() + n];
        c = uint8_t(c + by);
    }
}

}  // namespace nue::legacy::sm83::recomp
