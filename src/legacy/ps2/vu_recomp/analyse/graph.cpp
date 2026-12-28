// Nodes and edges (graph.hpp).
#include "analyse/graph.hpp"

namespace nue::legacy::ps2::vu_recomp {

namespace {

constexpr unsigned kLongestWait = 64;                            // cycles after which nothing is on its way any more

// The same things, those that change the divider's bits in the same order. When P comes among them does not matter.
bool same(const Arrivals& a, const Arrivals& b) {
    if (a.count != b.count) return false;
    const auto next = [](const Arrivals& list, unsigned& n) {
        while (n < list.count && list.list[n].kind == Arrival::elementary) ++n;
        return n < list.count ? &list.list[n++] : nullptr;
    };
    for (unsigned n = 0, m = 0;;) {
        const Arrival *const x = next(a, n), *const y = next(b, m);
        if (!x || !y) return x == y;
        if (x->kind != y->kind || x->bits != y->bits) return false;
    }
}

}  // namespace

Graph::Graph(const Code& code, const Places& places, const Limits& limits) : code_(code), places_(places), limits_(limits), at_place_(places.nodes().size()) {
    node(0, Pipeline{});
    for (unsigned n = 0; n < nodes_.size(); ++n) connect(n);
    nodes_[0].enters += 1;                                       // the start of the program
    for (const Node& n : nodes_) for (const Edge& e : n.edges) if (e.node >= 0) nodes_[size_t(e.node)].enters += 1;
    for (const Node& n : nodes_) if (n.edges.size() == 1 && n.edges[0].node >= 0) nodes_[size_t(n.edges[0].node)].follows = nodes_[size_t(n.edges[0].node)].enters == 1;
    find_live();
}

int Graph::node(unsigned place, const Pipeline& state) {
    std::vector<unsigned>& here = at_place_[place];
    for (const unsigned n : here) if (nodes_[n].before == state) return int(n);
    if (!nodes_.empty() && (here.size() >= limits_.states || nodes_.size() >= limits_.nodes)) return -1;
    here.push_back(unsigned(nodes_.size()));
    Node n;
    n.place = place;
    n.before = state;
    nodes_.push_back(n);
    return int(nodes_.size()) - 1;
}

Edge Graph::leave(Edge::Kind kind, const Place& place, bool jump, const Pipeline& state) {
    Edge e;
    e.kind = kind;
    e.way = unsigned(leaves_.size());
    for (unsigned n = 0; n < leaves_.size(); ++n) {
        const Leave& l = leaves_[n];
        if (l.place.at == place.at && l.place.after == place.after && l.place.last == place.last && l.jump == jump && l.state == state) { e.way = n; return e; }
    }
    leaves_.push_back({place, jump, state});
    return e;
}

// To the next place, with what nobody waits for any more taken for there
Edge Graph::edge(Edge::Kind kind, unsigned place, Pipeline state, Arrivals arrivals) {
    const PlaceNode& to = places_.nodes()[place];
    state.settle(to.ahead, arrivals);
    const int n = to.known ? node(place, state) : -1;
    if (to.known && n < 0) ++over_;
    Edge e;
    if (n < 0) e = leave(kind, to.place, false, state);
    e.kind = kind;
    e.node = n;
    e.arrivals = arrivals;
    return e;
}

void Graph::connect(unsigned from) {
    const PlaceNode& place = places_.nodes()[nodes_[from].place];
    const Instruction& i = code_.at(place.place.at);
    Pipeline state = nodes_[from].before;
    Arrivals arrivals;
    const unsigned cycles = state.begin(i, arrivals);
    {
        Node& n = nodes_[from];
        n.state = state;
        n.cycles = cycles;
        n.arrivals = arrivals;
    }
    state.execute(i);
    std::vector<Edge> edges;
    if (place.place.last) {
        Node& n = nodes_[from];
        n.rest = state.finish(n.last_arrivals);
    } else if (state.kicked) {
        const PlaceNode& to = places_.nodes()[place.next[0].place];
        if (to.known) nodes_[from].natural = state.cycles_to(code_.at(to.place.at));
        packets(edges, place.next[0].place, state);              // XGKICK is no branch
    } else {
        for (const Follower& f : place.next) {
            Edge e = edge(Edge::Kind(f.kind), f.place, state, {});
            e.landing_at = places_.nodes()[f.place].place.after;
            edges.push_back(e);
        }
        if (place.open) edges.push_back(leave(Edge::elsewhere, {place.place.after, 0, i.end}, true, state));
    }
    nodes_[from].edges = std::move(edges);
}

// Behind an XGKICK the program may have to wait for the packet before it, and how long only the packets know. Most of the time it does not wait, or so long that nothing is on its way any more: each length of the wait that
// leaves the pipelines in a different state is a way of its own.
void Graph::packets(std::vector<Edge>& edges, unsigned place, const Pipeline& state) {
    const PlaceNode& to = places_.nodes()[place];
    edges.push_back(edge(Edge::always, place, state, {}));
    if (!to.known) return;
    const unsigned natural = state.cycles_to(code_.at(to.place.at));
    std::vector<Edge> waits;
    Pipeline last_state;
    for (unsigned cycles = natural + 1; cycles <= kLongestWait; ++cycles) {
        Pipeline waited = state;
        Arrivals arrivals;
        waited.wait(cycles - 1, arrivals);
        Pipeline settled = waited;
        Arrivals settled_arrivals = arrivals;
        settled.settle(to.ahead, settled_arrivals);
        if (!waits.empty() && settled == last_state && same(settled_arrivals, waits.back().arrivals)) {
            waits.back().cycles = cycles;
            continue;
        }
        if (waits.size() == limits_.waits) {
            ++over_;
            waits.push_back(leave(Edge::waited, to.place, false, state));
            waits.back().waits = true;
            break;
        }
        waits.push_back(edge(Edge::waited, place, waited, arrivals));
        waits.back().cycles = cycles;
        last_state = settled;
    }
    waits.back().cycles = 0;
    edges.insert(edges.end(), waits.begin(), waits.end());
}

// ---------------------------------------------------------------------------------------------------- which flags somebody reads
void Graph::find_live() {
    // Where the translation ends, everything that can be seen from there
    const auto all_of = [](const Pipeline& p) {
        Lists l;
        l.set(Lists::mac, (2u << seen(p.mac)) - 1);
        l.set(Lists::low, (2u << seen(p.mac)) - 1);
        l.set(Lists::tally, (2u << seen(p.sticky)) - 1);
        l.set(Lists::clip, (2u << seen(p.clip)) - 1);
        l.set(Lists::old, (1u << p.chain_length) - 1);
        return l;
    };
    const auto before = [&](const Node& n) {
        const Instruction& i = code_.at(places_.nodes()[n.place].place.at);
        const Lists& after = n.live_after;
        Lists l = after;
        // A pair that adds a version: what is number 1 behind it was number 0 before
        if (leaves_flags(i.upper)) {
            l.set(Lists::mac, after.of(Lists::mac) >> 1);
            l.set(Lists::low, after.of(Lists::low) >> 1);
        }
        if (leaves_flags(i.upper) || i.lower == Lower::fsset) {
            const unsigned grows = i.lower != Lower::fsset ? after.of(Lists::tally) & 1 : 0;           // the new one is made from the old one
            l.set(Lists::tally, after.of(Lists::tally) >> 1 | grows);
        }
        if (sets_clip(i)) l.set(Lists::clip, after.of(Lists::clip) >> 1 | (i.upper == Upper::clip ? after.of(Lists::clip) & 1 : 0));
        if (i.vi_written && i.vi_late && n.state.chain_length && n.state.chain == i.vi_written) l.set(Lists::old, after.of(Lists::old) >> 1);
        else l.set(Lists::old, 0);
        if (reads_mac(i.lower)) l.add(Lists::mac, seen(n.state.mac));
        if (reads_status(i.lower)) {
            l.add(Lists::low, seen(n.state.mac));
            l.add(Lists::tally, seen(n.state.sticky));
        }
        if (reads_clip(i.lower)) l.add(Lists::clip, seen(n.state.clip));
        if (vu::is_conditional(i.lower)) for (const unsigned reg : {i.ls, i.lt}) if (n.state.old_of(reg) >= 0) l.add(Lists::old, unsigned(n.state.old_of(reg)));
        return l;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t k = nodes_.size(); k-- > 0;) {
            Node& n = nodes_[k];
            Lists after;
            if (n.edges.empty()) for (const Lists::List list : {Lists::mac, Lists::low, Lists::tally, Lists::clip}) after.add(list, 0);
            for (const Edge& e : n.edges) after.bits |= e.node >= 0 ? nodes_[size_t(e.node)].live.bits : all_of(leaves_[e.way].state).bits;
            n.live_after = after;
            const Lists live = before(n);
            if (live.bits == n.live.bits) continue;
            n.live = live;
            changed = true;
        }
    }
}

}  // namespace nue::legacy::ps2::vu_recomp
