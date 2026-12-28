// Starts that are not one (program.h). Data that was read as code names addresses at random, and a guess can be wrong; what contradicts something that is
// known better goes, with a line in Program::notes.
#include "uses.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <unordered_map>
#include <utility>

namespace nue::x64recomp {
namespace {

// How much speaks for a function. A function that code calls is worth as much as the code that does.
enum Rank : uint8_t { kNothing, kGuessed, kPointedAt, kCalled, kNamed };

class Pruner {
public:
    explicit Pruner(Program& program) : p_(program) {}

    bool run() {
        bool any = false;
        for (;;) {
            dropping_.clear();
            again_.clear();
            weigh();
            for (const auto& [rva, f] : p_.functions) judge(f);
            if (dropping_.empty() && again_.empty()) return any;
            any = true;
            carry_out();
        }
    }

private:
    void weigh() {
        ranks_.clear();
        ranks_.reserve(p_.functions.size());
        std::vector<uint64_t> open;
        const auto from = [&](Origin origin, Rank own, Rank reached) {
            for (const auto& [rva, f] : p_.functions)
                if (f.origin == origin && ranks_.emplace(rva, own).second) open.push_back(rva);
            while (!open.empty()) {
                const Function* f = p_.function_at(open.back());
                open.pop_back();
                each_use(*f, [&](uint64_t rva, const Step&) { if (p_.functions.count(rva) && ranks_.emplace(rva, reached).second) open.push_back(rva); });
            }
        };
        from(Origin::Image, kNamed, kCalled);
        from(Origin::Pointer, kPointedAt, kPointedAt);
        from(Origin::Guess, kGuessed, kGuessed);
    }

    Rank rank(const Function& f) const { const auto it = ranks_.find(f.rva); return it == ranks_.end() ? kNothing : it->second; }

    void drop(const Function& f, bool for_good, const char* why, uint64_t other = kNone) {
        if (!dropping_.insert(f.rva).second) return;
        if (for_good) p_.dropped.insert(f.rva);
        if (other == kNone) p_.note(f.rva, "not a function after all: %s", why);
        else p_.note(f.rva, "not a function after all: %s %s", why, p_.symbol(other).c_str());
    }

    void judge(const Function& s) {
        const Rank mine = rank(s);
        if (mine == kNothing) { drop(s, false, "only code that turned out not to be code went there"); return; }
        if (mine <= kPointedAt) {
            if (s.unreadable) { drop(s, true, "it runs into something that is not code"); return; }
            uint64_t bad = kNone;
            each_use(s, [&](uint64_t rva, const Step&) { if (p_.dropped.count(rva)) bad = rva; });
            if (bad != kNone) { drop(s, true, "it goes to a place that is none,", bad); return; }
        }
        if (!(p_.code.at(s.rva) & CodeMap::kInside)) return;
        const Function* p = owner_of(p_, s.rva, &s);
        if (!p || dropping_.count(p->rva)) return;
        const Rank theirs = rank(*p);
        if (mine >= kPointedAt)
            if (const Step* call = doubtful_call(*p, s.rva)) {
                p_.last_calls.insert(call->rva);
                p_.note(call->rva, "this call does not come back: what is behind it runs over the start of %s", p_.symbol(s.rva).c_str());
                again_.insert(p->rva);
                return;
            }
        if (mine < kCalled || theirs < kCalled) {
            if (theirs >= mine) drop(s, true, "it lies inside an instruction of", p->rva); else drop(*p, true, "it runs over the start of", s.rva);
        } else if (theirs == kNamed && mine == kCalled) {
            drop(s, true, "it lies inside an instruction of", p->rva);
        } else {
            p_.note(s.rva, "it lies inside an instruction of %s, and both are named: both stay", p_.symbol(p->rva).c_str());
        }
    }

    // The instruction of `f` over `rva` follows a call without a jump in between: whether `f` has code there depends on that call coming back. Null: it does
    // not.
    static const Step* doubtful_call(const Function& f, uint64_t rva) {
        auto it = std::upper_bound(f.steps.begin(), f.steps.end(), rva, [](uint64_t v, const Step& s) { return v < s.rva; });
        if (it == f.steps.begin()) return nullptr;
        for (--it; it != f.steps.begin() && !std::binary_search(f.labels.begin(), f.labels.end(), it->rva); --it) {
            const Step& before = *std::prev(it);
            if (before.next() != it->rva || !before.falls_through()) return nullptr;
            if (before.flow == Flow::Call || before.flow == Flow::CallIndirect) return &before;
        }
        return nullptr;
    }

    void carry_out() {
        for (auto it = p_.functions.begin(); it != p_.functions.end(); ++it) {
            if (dropping_.count(it->first)) {
                if (it != p_.functions.begin()) again_.insert(std::prev(it)->first);       // it had ended here
                continue;
            }
            each_use(it->second, [&](uint64_t rva, const Step&) { if (dropping_.count(rva)) again_.insert(it->first); });
        }
        for (const uint64_t rva : dropping_) {
            const Function& f = *p_.function_at(rva);
            for (const Step& s : f.steps) {
                if (!(p_.code.at(s.rva) & CodeMap::kInside)) { p_.code.remove(s.rva, s.length); continue; }
                if (const Function* other = owner_of(p_, s.rva, &f)) again_.insert(other->rva);       // it reads these bytes too: again, for the map
                p_.code.remove(s.rva, s.length);
            }
            p_.functions.erase(rva);
        }
        for (const uint64_t rva : dropping_) again_.erase(rva);
        rebuild_functions(p_, std::vector<uint64_t>(again_.begin(), again_.end()));
    }

    Program& p_;
    std::unordered_map<uint64_t, Rank> ranks_;
    std::set<uint64_t> dropping_, again_;
};

}  // namespace

bool prune(Program& program) { return Pruner(program).run(); }

}  // namespace nue::x64recomp
