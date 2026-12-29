#include "shaders/vertex/flow.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace nue::legacy::ps3::rsx::shaders::vertex {
namespace {

constexpr uint32_t kNone = 0xffffffff;
using What = Node::What;

bool goes(const Instruction& in) { return flow(in) != Flow::None && !never_taken(in); }

class Structurer {
public:
    explicit Structurer(const Program& program) : p_(program) {}

    bool run(std::vector<Routine>& routines) {
        if (!routine(p_.start)) return false;
        for (auto& [entry, r] : done_) if (entry == p_.start) routines.insert(routines.begin(), std::move(r)); else routines.push_back(std::move(r));
        return true;
    }

private:
    bool routine(uint32_t entry) {
        if (done_.contains(entry)) return true;
        if (!open_.insert(entry).second) return false;        // it calls itself, directly or not
        Routine r;
        r.entry = entry;
        main_ = entry == p_.start;
        std::set<uint32_t> calls;
        calls_.swap(calls);
        const bool good = region(entry, p_.end(), kNone, kNone, r.body);
        calls_.swap(calls);
        if (!good) return false;
        for (const uint32_t c : calls) if (!routine(c)) return false;
        open_.erase(entry);
        done_.emplace(entry, std::move(r));
        return true;
    }

    uint32_t last_way_back(uint32_t to, uint32_t end) const {
        for (uint32_t i = end; i-- > to;) if (goes(p_.at(i)) && flow(p_.at(i)) == Flow::Jump && p_.at(i).target == to) return i;
        return kNone;
    }

    static void straight(Body& to, uint32_t slot) {
        if (!to.empty() && to.back().what == What::Straight && to.back().to == slot) { ++to.back().to; return; }
        Node n;
        n.from = slot;
        n.to = slot + 1;
        to.push_back(std::move(n));
    }
    static Node& node(Body& to, What what, uint32_t slot) {
        Node n;
        n.what = what;
        n.from = slot;
        to.push_back(std::move(n));
        return to.back();
    }

    // The slots [at, end); head, exit: of the loop around them. False: something in it goes neither to a slot of its own, ahead, nor to one of these.
    bool region(uint32_t at, uint32_t end, uint32_t head, uint32_t exit, Body& to) {
        while (at < end) {
            if (at != head) {
                if (const uint32_t last = last_way_back(at, end); last != kNone) {
                    Body body;
                    if (!region(at, last + 1, at, last + 1, body)) return false;
                    node(to, What::Loop, at).stay = std::move(body);
                    at = last + 1;
                    continue;
                }
            }
            const Instruction& in = p_.at(at);
            const Flow way = goes(in) ? flow(in) : Flow::None;
            const bool may_stay = is_conditional(in);
            uint32_t next = at + 1;
            switch (way) {
                case Flow::None: straight(to, at); break;
                case Flow::ComputedJump: return false;
                case Flow::Call:
                    node(to, What::Call, at).to = in.target;
                    calls_.insert(in.target);
                    break;
                case Flow::Return:
                    node(to, What::Return, at);
                    if (!may_stay) return true;
                    break;
                case Flow::Jump:
                    if (in.end) return false;             // an end that a branch may go round
                    if (in.target == exit || in.target == head) {
                        node(to, in.target == exit ? What::Break : What::Continue, at);
                        if (!may_stay) return true;
                        break;
                    }
                    if (in.target <= at || in.target > end) return false;
                    next = in.target;
                    if (!may_stay) { straight(to, at); break; }
                    if (!choice(at, end, head, exit, to, next)) return false;
                    break;
            }
            if (in.end) {
                // The end bit of a subroutine's last instruction ends the program there, which a function cannot do for the one that called it.
                if (!main_) return false;
                node(to, What::Finish, at);
                return true;
            }
            at = next;
        }
        return end != p_.end();                               // behind the last slot there is nothing
    }

    // A branch over [at + 1, target). When the part ends with a branch over a second one, that is the part for the other case.
    bool choice(uint32_t at, uint32_t end, uint32_t head, uint32_t exit, Body& to, uint32_t& next) {
        const uint32_t target = p_.at(at).target, last = target - 1;
        Node n;
        n.what = What::Choice;
        n.from = at;
        const Instruction& over = p_.at(last);
        const bool has_other = last > at && goes(over) && flow(over) == Flow::Jump && !is_conditional(over) && !over.end && over.target > target && over.target <= end && over.target != exit
            && over.target != head;
        if (has_other) {
            if (!region(at + 1, last, head, exit, n.stay) || !region(target, over.target, head, exit, n.leave)) return false;
            straight(n.stay, last);
            next = over.target;
        } else if (!region(at + 1, target, head, exit, n.stay)) return false;
        to.push_back(std::move(n));
        return true;
    }

    const Program& p_;
    bool main_ = true;
    std::map<uint32_t, Routine> done_;
    std::set<uint32_t> open_, calls_;
};

}  // namespace

bool plan(const Program& p, Plan& to, std::string& error) {
    to = {};
    std::set<uint32_t> stretches{p.start}, reached;
    std::vector<std::pair<uint32_t, uint32_t>> open{{p.start, p.start}};       // a slot, and the one that leads there
    bool computed = false;
    while (!open.empty()) {
        const auto [at, from] = open.back();
        open.pop_back();
        if (!p.has(at)) {
            error = at == p.start ? "the program does not have its first slot, " + std::to_string(at) : "slot " + std::to_string(from) + " leads to slot " + std::to_string(at) + ", which the program does not have";
            return false;
        }
        if (!reached.insert(at).second) continue;
        const Instruction& in = p.at(at);
        const Flow way = goes(in) ? flow(in) : Flow::None;
        if (way == Flow::Jump || way == Flow::Call) { open.push_back({in.target, at}); stretches.insert(in.target); }
        computed |= way == Flow::ComputedJump;
        if (in.end) continue;
        if (way == Flow::None || way == Flow::Call || is_conditional(in)) {
            open.push_back({at + 1, at});
            if (way != Flow::None) stretches.insert(at + 1);
        }
    }
    if (!computed && Structurer(p).run(to.routines)) { to.structured = true; return true; }
    to.routines.clear();
    if (computed) for (uint32_t i = p.first; i < p.end(); ++i) stretches.insert(i);          // it may go to any of them
    to.stretches.assign(stretches.begin(), stretches.end());
    return true;
}

}  // namespace nue::legacy::ps3::rsx::shaders::vertex
