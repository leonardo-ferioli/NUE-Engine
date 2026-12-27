// From starts and followed code to functions that lie one behind the other: each reaches from its start to the last instruction that anything led to before the next
// start. What then goes from one function into the middle of another is a function that nobody had seen, or a second entry. Where the two parts have nothing else to do
// with each other the function is divided there; otherwise it becomes a flat one, which can be entered inside.
#include "analyse/explore.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include <fmt/format.h>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr int kDivisions = 32;                          // attempts at one function

struct Range {
    uint32_t start = 0, end = 0;
    bool flat = false, lost = false, given = false;     // lost: a bctr of it goes nobody knows where; given: its size was
    std::set<uint32_t> entries;
    bool has(uint32_t address) const { return address - start < end - start; }
};

class Extents {
public:
    explicit Extents(Explorer& e) : e_(e), code_(e.code), unit_(e.unit) {}

    void run() {
        find_ranges();
        for (const Range& r : ranges_) each_edge(r, [&](uint32_t, uint32_t to) { if (!r.has(to)) want(to); });
        want_pointers();
        unit_.functions.clear();
        for (size_t n = 0; n < ranges_.size(); ++n) {
            const auto wanted = wanted_.find(n);
            if (wanted == wanted_.end()) put(ranges_[n]);
            else divide(ranges_[n], wanted->second);
        }
        unit_.jump_tables = e_.tables;
        for (const auto& [at, table] : unit_.options.jump_tables) unit_.jump_tables.insert_or_assign(at, table);
        blank();
    }

private:
    void find_ranges() {
        for (const auto& [start, s] : e_.starts) {
            if (s.outside) continue;
            Range r;
            r.start = start;
            r.end = e_.end_of(start);
            r.given = s.size != 0;
            if (!r.given) {
                while (r.end > start + 4 && !code_.is(r.end - 4, kReached)) r.end -= 4;
            }
            const auto lost = e_.lost.lower_bound(start);
            r.lost = lost != e_.lost.end() && *lost < r.end;
            r.flat = r.lost || unit_.options.flat_functions.contains(start);
            if (const auto entries = e_.entries.find(start); entries != e_.entries.end())
                for (const uint32_t entry : entries->second) if (r.has(entry)) r.entries.insert(entry);
            ranges_.push_back(std::move(r));
        }
    }
    size_t around(uint32_t address) const {                                     // ranges_.size(): none
        const auto after = std::upper_bound(ranges_.begin(), ranges_.end(), address, [](uint32_t a, const Range& r) { return a < r.start; });
        if (after == ranges_.begin()) return ranges_.size();
        const auto r = std::prev(after);
        return r->has(address) ? size_t(r - ranges_.begin()) : ranges_.size();
    }
    // f(where, where to) for each jump of the function, those of its tables included.
    template <class F> void each_edge(const Range& r, F f) const {
        for (uint32_t at = r.start; at < r.end; at += 4) {
            const Op op = code_.op(at);
            if ((op != Op::b && op != Op::bc && op != Op::bcctr) || !code_.is(at, kReached)) continue;
            const Insn i = code_.at(at);
            if (i.link()) continue;
            if (op == Op::bcctr) {
                const auto table = e_.tables.find(at);
                if (table != e_.tables.end()) for (const uint32_t to : table->second.labels) if (code_.has(to) && !unit_.external(to)) f(at, to);
            } else if (!unit_.linked.contains(at)) {
                if (const uint32_t to = unit_.branch_target(i); code_.has(to) && !unit_.external(to)) f(at, to);
            }
        }
    }
    void want(uint32_t to) {
        if (!code_.is(to, kReached) || code_.is(to, kStart) || (to & 3)) return;
        if (const size_t n = around(to); n < ranges_.size() && ranges_[n].start != to) wanted_[n].insert(to);
    }
    // An address that is written down somewhere is one that a call may go to. But not the entries of a table that was read, and not the address of a row of `b`.
    void want_pointers() {
        for (const CodePointer& c : unit_.program.pointers) {
            if (c.target_section == kPpcLinked || e_.in_table(c.at) || (code_.has(c.at & ~3u) && e_.labels.contains(c.target))) continue;
            want(c.target);
        }
        for (const uint32_t to : e_.named) if (!e_.labels.contains(to)) want(to);
        each_mention(e_, false, [&](uint32_t at, uint32_t to) { if (!e_.in_table(at) && placed_like_a_start(code_, to)) want(to); });
        // The labels of a table that could not be read stand in the data all the same: every word that names a place in a function with a lost bctr may be one.
        if (!e_.lost.empty())
            each_mention(e_, true, [&](uint32_t, uint32_t to) { if (const size_t n = around(to); n < ranges_.size() && ranges_[n].lost) want(to); });
    }

    // At every place of `wanted` that no jump of the function passes by. A jump to such a place does not pass it: it goes to the start of a function.
    void divide(const Range& r, const std::set<uint32_t>& wanted) {
        if (r.flat) {
            Range whole = r;
            whole.entries.insert(wanted.begin(), wanted.end());
            return put(whole);
        }
        std::vector<std::pair<uint32_t, uint32_t>> edges;
        each_edge(r, [&](uint32_t at, uint32_t to) { if (r.has(to) && to != r.start) edges.emplace_back(at, to); });
        std::vector<uint32_t> cuts(wanted.begin(), wanted.end());
        for (int round = 0; !cuts.empty(); ++round) {
            if (round == kDivisions) { cuts.clear(); break; }
            std::vector<int64_t> passed(cuts.size() + 1);                       // how many jumps begin to pass at each cut, and at the end of the sum: pass it
            for (const auto& [at, to] : edges) {
                if (std::binary_search(cuts.begin(), cuts.end(), to)) continue;
                const auto first = std::upper_bound(cuts.begin(), cuts.end(), std::min(at, to)), last = std::upper_bound(cuts.begin(), cuts.end(), std::max(at, to));
                ++passed[size_t(first - cuts.begin())];
                --passed[size_t(last - cuts.begin())];
            }
            std::vector<uint32_t> left;
            int64_t now = 0;
            for (size_t n = 0; n < cuts.size(); ++n) if ((now += passed[n]) == 0) left.push_back(cuts[n]);
            if (left.size() == cuts.size()) break;
            cuts = std::move(left);
        }
        uint32_t start = r.start;
        for (size_t n = 0; n <= cuts.size(); ++n) {
            Range part;
            part.start = start;
            part.end = n < cuts.size() ? cuts[n] : r.end;
            part.given = r.given;
            for (auto w = wanted.upper_bound(part.start); w != wanted.end() && *w < part.end; ++w) part.entries.insert(*w);
            part.flat = !part.entries.empty();
            code_.mark(part.start, kStart);
            put(part);
            start = part.end;
        }
    }

    void put(const Range& r) {
        Function f;
        f.address = r.start;
        f.size = r.end - r.start;
        f.name = fmt::format("{}_{:08X}", unit_.program.name, r.start);
        f.flat = r.flat;
        f.entries = r.entries;
        if (!r.flat && !r.given)
            for (uint32_t at = r.start; at < r.end; at += 4)
                if (const Op op = code_.op(at); (op == Op::b || op == Op::bc) && !code_.is(at, kReached)) blank_.push_back(at);
        unit_.functions.emplace(r.start, std::move(f));
    }

    // Whoever reads the program after this takes a word for an instruction when it is one. In the tool's copy of the image, which nobody runs, the words of tables become
    // zeros, which are none; so do words between the blocks of a function that would pass for jumps, and lead into other functions.
    void blank() {
        const auto zero = [&](uint32_t at) {
            const Code::Part* p = code_.part(at);
            uint8_t* bytes = const_cast<uint8_t*>(p->bytes) + (at - p->begin);
            bytes[0] = bytes[1] = bytes[2] = bytes[3] = 0;
        };
        for (const Code::Part& p : code_.parts())
            for (size_t n = 0; n < p.marks.size(); ++n) if (p.marks[n] & kTable) zero(p.begin + uint32_t(n * 4));
        for (const uint32_t at : blank_) zero(at);
    }

    Explorer& e_;
    Code& code_;
    Unit& unit_;
    std::vector<Range> ranges_;                         // by address
    std::map<size_t, std::set<uint32_t>> wanted_;       // of each: places inside that something outside goes to
    std::vector<uint32_t> blank_;
};
}  // namespace

void write_functions(Explorer& e) { Extents(e).run(); }

}  // namespace nue::legacy::ppc::tool::analysis
