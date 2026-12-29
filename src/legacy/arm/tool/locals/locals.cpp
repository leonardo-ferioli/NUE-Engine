// Everything is worked out for all registers at once, each by itself: where its local may differ from the context, and where its value is still wanted. Then the ones that
// save more than they cost are chosen, and only their names change in the text.
#include "tool/locals/locals.hpp"

#include "tool/locals/scan.hpp"

#include <algorithm>
#include <unordered_set>

namespace nue::legacy::arm::tool::locals {
namespace {
constexpr double kRare = 1.0 / 64;                      // what runs only where the guest stops, waits or meets a device

// A place in the text where something goes in, and how far it stands for what was there.
struct Piece {
    uint32_t at = 0, to = 0;
    enum Rank : uint8_t { Behind, Before, Name } rank = Name;
    uint32_t order = 0;                                 // among those of one place and rank
    std::string text;
};

class Pass {
public:
    Pass(const Machine& machine, std::string_view text) : m_(machine), t_(text) {}

    Result run() {
        Result r;
        if (!t_.read(&r.refused) || !read_graph(t_, m_.function(), g_, &r.refused)) return r;
        facts_.resize(g_.nodes.size());
        for (size_t i = 0; i < g_.nodes.size(); ++i) if (!scan(m_, t_, g_.nodes[i], facts_[i], &r.refused)) return r;
        same_mode();
        dirty();
        wanted();
        kept_ = m_.choose(gain());
        if (kept_.none()) return r;
        std::unordered_set<std::string> names;
        for (uint32_t k = 0; k < m_.registers(); ++k) if (kept_.test(k)) for (std::string& name : m_.names(k)) names.insert(std::move(name));
        for (size_t i = 0; i < t_.size(); ++i) if (t_.word(i) && names.count(std::string(t_[i]))) { r.refused = "its own name " + std::string(t_[i]); return r; }
        write();
        r.changed = true;
        r.kept = kept_;
        r.loads = loads_;
        r.stores = stores_;
        return r;
    }
    std::string take() { return std::move(out_); }

private:
    // The rounding mode is the host processor's, and the compiler knows nothing of it: of two equal calculations with a call between them it keeps one, although the callee may
    // have changed the mode. Operands that come out of the context again are not equal to it. So a function that calculates takes nothing for unchanged behind a call.
    void same_mode() {
        if (std::none_of(facts_.begin(), facts_.end(), [](const Facts& f) { return f.rounds; })) return;
        for (Facts& f : facts_) if (f.changes.any()) f.changes |= f.sees;
    }

    // ---- where a local may have a value that the context has not
    void dirty() {
        const size_t n = g_.nodes.size();
        dirty_.assign(n, {});
        for (bool more = true; more;) {
            more = false;
            for (size_t i = 0; i < n; ++i) {
                const Facts& f = facts_[i];
                if (f.leaves) continue;
                const Set out = (f.poll ? dirty_[i] : dirty_[i] & ~f.sees & ~f.changes) | f.writes;
                for (const uint32_t to : g_.nodes[i].next) if ((out & ~dirty_[to]).any()) { dirty_[to] |= out; more = more || to <= i; }
            }
        }
    }
    // Stored before the statement, always or if it comes to that.
    Set stored(size_t i) const { return facts_[i].poll || !facts_[i].accesses.empty() ? dirty_[i] : dirty_[i] & facts_[i].sees; }

    // ---- where the value of a local is read before it is written. To store one that may have changed is to read it
    void wanted() {
        const size_t n = g_.nodes.size();
        std::vector<Set> before(n);
        wanted_.assign(n, {});
        for (bool more = true; more;) {
            more = false;
            for (size_t i = n; i-- > 0;) {
                const Facts& f = facts_[i];
                Set out;
                if (!f.leaves) for (const uint32_t to : g_.nodes[i].next) out |= before[to];
                wanted_[i] = out;
                const Set in = f.reads | stored(i) | (f.poll ? out : out & ~f.defines & ~f.changes);
                if (in != before[i]) { before[i] = in; more = true; }
            }
        }
    }
    // Loaded behind the statement, and behind the brace of a catch.
    Set loaded(size_t i) const {
        const Facts& f = facts_[i];
        if (f.leaves) return {};
        if (g_.nodes[i].kind == Node::Landing) return wanted_[i];
        return f.poll ? wanted_[i] : wanted_[i] & f.changes & ~f.writes;
    }

    // What each register saves: an access of the context for every use, less what is loaded and stored for it.
    std::vector<double> gain() const {
        std::vector<double> gain(m_.registers(), 0.0);
        const auto count = [&](const Set& s, double w) { if (s.any()) for (uint32_t k = 0; k < gain.size(); ++k) if (s.test(k)) gain[k] += w; };
        for (size_t i = 0; i < g_.nodes.size(); ++i) {
            const Facts& f = facts_[i];
            double often = 1;
            for (uint32_t k = 0; k < std::min(g_.nodes[i].depth, 4u); ++k) often *= 8;
            const bool seldom = f.poll || !f.accesses.empty() || g_.nodes[i].kind == Node::Landing;
            count(f.reads, often);
            count(f.writes, often);
            count(stored(i), f.rare ? -kRare : seldom ? -often * kRare : -often);
            count(loaded(i), seldom ? -often * kRare : -often);
        }
        count(wanted_[0], -1);
        return gain;
    }

    // ---- the text
    std::string list(const Set& s, std::string (Machine::*one)(uint32_t) const, uint32_t& counted) const {
        std::string text;
        for (uint32_t k = 0; k < m_.registers(); ++k) if (s.test(k)) { text += (text.empty() ? "" : " ") + (m_.*one)(k); ++counted; }
        return text;
    }
    std::string stores(const Set& s) { return list(s, &Machine::store, stores_); }
    std::string loads(const Set& s) { return list(s, &Machine::load, loads_); }

    void put(uint32_t at, Piece::Rank rank, uint32_t order, std::string text) { pieces_.push_back({at, at, rank, order, std::move(text)}); }
    // Tokens of the text with the names of the locals.
    std::string named(size_t node, uint32_t first, uint32_t last) const {
        if (first == last) return {};
        std::string text;
        uint32_t at = t_.token(first).at;
        const uint32_t end = t_.token(last - 1).end;
        std::vector<const Edit*> edits;
        for (const Edit& e : facts_[node].edits) if (kept_.test(e.reg) && e.from >= at && e.to <= end) edits.push_back(&e);
        std::stable_sort(edits.begin(), edits.end(), [](const Edit* a, const Edit* b) { return a->from < b->from; });
        for (const Edit* e : edits) { text.append(t_.text().substr(at, e->from - at)).append(e->text); at = e->to; }
        return text.append(t_.text().substr(at, end - at));
    }
    std::vector<std::string> arguments(size_t node, const std::vector<std::pair<uint32_t, uint32_t>>& list) const {
        std::vector<std::string> named_ones;
        for (const auto& [first, last] : list) named_ones.push_back(named(node, first, last));
        return named_ones;
    }

    // The accesses of statements that stand together and count up from one name are one block transfer: the first asks for all of them.
    std::string guards(size_t node, const Set& store) {
        const auto simple = [&](size_t i) { return g_.nodes[i].kind == Node::Statement && !g_.nodes[i].bare && !facts_[i].accesses.empty() && facts_[i].sees.none(); };
        std::string text;
        std::vector<Access>& own = facts_[node].accesses;
        for (size_t k = 0; k < own.size(); ++k) {
            const Access a = own[k];
            if (a.kind == Word::None) continue;                         // an earlier one spoke for it
            const std::vector<std::string> words = arguments(node, a.arguments);
            std::string highest = words.front();
            uint32_t top = a.offset;
            const auto take = [&](size_t i, size_t from) {
                for (size_t j = from; j < facts_[i].accesses.size(); ++j) {
                    Access& b = facts_[i].accesses[j];
                    if (b.kind != a.kind || b.base != a.base || b.offset < a.offset || b.offset > a.offset + 256) return false;
                    if (b.offset > top) {
                        top = b.offset;
                        highest = named(i, b.arguments.front().first, b.arguments.front().second);
                    }
                    b.kind = Word::None;
                }
                return true;
            };
            if (!a.base.empty() && a.kind != Word::Aligned && take(node, k + 1) && simple(node))
                for (size_t i = node + 1; i < g_.nodes.size() && simple(i); ++i) if (!take(i, 0)) break;
            text += (text.empty() ? "" : " ") + m_.guard(a.kind, words, highest, stores(store));
        }
        return text;
    }

    void write() {
        // The locals stand at the head, in front of everything that a goto could pass.
        std::string head = "\n   ";
        for (uint32_t k = 0; k < m_.registers(); ++k) if (kept_.test(k)) { head += " " + m_.declaration(k, wanted_[0].test(k)); loads_ += wanted_[0].test(k); }
        put(t_.token(g_.nodes[0].first).end, Piece::Behind, 0, head);
        const uint32_t count = uint32_t(g_.nodes.size());
        for (uint32_t i = 1; i < count; ++i) {
            const Node& n = g_.nodes[i];
            const Facts& f = facts_[i];
            const Set store = stored(i) & kept_, load = loaded(i) & kept_;
            if (n.kind == Node::Landing) {
                if (load.any()) put(t_.token(n.first).end, Piece::Behind, ~i, " " + loads(load));
                continue;
            }
            if (f.poll && (store.any() || load.any())) {
                pieces_.push_back({t_.token(n.first).at, t_.token(n.last - 1).end, Piece::Name, uint32_t(pieces_.size()), m_.poll(arguments(i, f.arguments), stores(store), loads(load))});
                continue;
            }
            for (const Edit& e : f.edits) if (kept_.test(e.reg)) pieces_.push_back({e.from, e.to, Piece::Name, uint32_t(pieces_.size()), e.text});
            std::string before, behind;
            if (store.any() && !f.poll) {
                const Set always = store & f.sees, perhaps = store & ~f.sees;
                if (always.any()) before = stores(always);
                if (perhaps.any()) if (const std::string more = guards(i, perhaps); !more.empty()) before += (before.empty() ? "" : " ") + more;
            }
            if (load.any() && !f.poll) behind = loads(load);
            if (before.empty() && behind.empty()) continue;
            const bool head_of = n.kind == Node::Head;
            const uint32_t from = t_.token(head_of ? n.outer_first : n.first).at, to = t_.token((head_of ? n.outer_last : n.last) - 1).end;
            if (n.bare || !before.empty()) put(from, Piece::Before, i, (n.bare ? "{ " : "") + before + (before.empty() ? "" : " "));
            if (n.bare || !behind.empty()) put(to, Piece::Behind, ~i, (behind.empty() ? "" : " ") + behind + (n.bare ? " }" : ""));
        }
        std::stable_sort(pieces_.begin(), pieces_.end(), [](const Piece& a, const Piece& b) { return a.at != b.at ? a.at < b.at : a.rank != b.rank ? a.rank < b.rank : a.order < b.order; });
        out_.reserve(t_.text().size() + t_.text().size() / 4);
        uint32_t at = 0;
        for (const Piece& p : pieces_) {
            out_.append(t_.text().substr(at, p.at - at)).append(p.text);
            at = p.to;
        }
        out_.append(t_.text().substr(at));
    }

    const Machine& m_;
    Text t_;
    Graph g_;
    std::vector<Facts> facts_;                          // by node, as the next two
    std::vector<Set> dirty_, wanted_;                   // before the statement; behind it
    Set kept_;
    std::vector<Piece> pieces_;
    uint32_t loads_ = 0, stores_ = 0;
    std::string out_;
};
}  // namespace

Set best(const std::vector<double>& gain, uint32_t from, uint32_t count, uint32_t most) {
    std::vector<uint32_t> order;
    for (uint32_t k = from; k < from + count; ++k) if (gain[k] > 0) order.push_back(k);
    std::stable_sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return gain[a] > gain[b]; });
    if (order.size() > most) order.resize(most);
    Set s;
    for (const uint32_t k : order) s.set(k);
    return s;
}

Result to_locals(const Machine& machine, std::string& text) {
    Pass pass(machine, text);
    Result r = pass.run();
    if (r.changed) text = pass.take();
    return r;
}

}  // namespace nue::legacy::arm::tool::locals
