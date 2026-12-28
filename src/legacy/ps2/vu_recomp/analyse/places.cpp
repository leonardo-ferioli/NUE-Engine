// The places of a program and what comes after each (places.hpp).
#include "analyse/places.hpp"

#include <algorithm>

namespace nue::legacy::ps2::vu_recomp {

Code::Code(const ProgramCode& program) : unit_(program.unit ? 1 : 0), begin_(std::min(program.begin & ~7u, kCodeBytes[unit_])) {
    const size_t room = kCodeBytes[unit_] - begin_, bytes = std::min(program.code.size(), room) & ~size_t(7);
    bytes_.assign(program.code.begin(), program.code.begin() + ptrdiff_t(bytes));
    end_ = begin_ + uint32_t(bytes);
    pairs_.reserve(bytes / 8);
    for (size_t at = 0; at < bytes; at += 8) pairs_.push_back(understood(unit_, bytes_.data() + at));
}

Places::Places(const Code& code, uint32_t start, const std::vector<uint32_t>& targets) : code_(code) {
    for (const uint32_t t : targets) targets_.push_back(t & code.mask() & ~7u);
    std::sort(targets_.begin(), targets_.end());
    targets_.erase(std::unique(targets_.begin(), targets_.end()), targets_.end());
    // A call that is only reached through a return gives the returns another place to go: once more from the start, until nothing is new
    for (size_t before = ~size_t(0); before != links_.size() + constants_.size();) {
        before = links_.size() + constants_.size();
        follow(start & code.mask() & ~7u);
    }
    look_ahead();
}

unsigned Places::place(const Place& p) {
    const auto [it, is_new] = index_.insert({p, unsigned(nodes_.size())});
    if (is_new) {
        PlaceNode n;
        n.place = p;
        n.known = code_.known(p.at);
        nodes_.push_back(n);
    }
    return it->second;
}

// Where a jump through this register can go: back behind the calls that put their link in it (behind all calls, when none of them does: it was moved, or kept in memory), to the numbers that the program gives it, and to
// what the port has seen
std::vector<uint32_t> Places::landings(const Instruction& i) const {
    std::vector<uint32_t> found = targets_;
    const auto add = [&](const Marks& marks, bool any) {
        for (const auto& [reg, address] : marks) if (any || reg == i.ls) found.push_back(address);
    };
    const size_t before = found.size();
    add(links_, false);
    if (found.size() == before && i.lower == Lower::jr) add(links_, true);
    add(constants_, false);
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

void Places::follow(uint32_t start) {
    nodes_.clear();
    index_.clear();
    const uint32_t mask = code_.mask();
    place({start, (start + 8) & mask, false});
    for (unsigned n = 0; n < nodes_.size(); ++n) {
        const Place p = nodes_[n].place;
        if (!nodes_[n].known) continue;
        const Instruction& i = code_.at(p.at);
        const uint32_t on = (p.after + 8) & mask;
        if (vu::is_link(i.lower) && i.lt) links_.insert({i.lt, on});
        if ((i.lower == Lower::iaddiu || i.lower == Lower::iaddi) && i.lt && i.ls == 0 && i.immediate >= 0 && uint32_t(i.immediate) < code_.bytes() / 8) constants_.insert({i.lt, uint32_t(i.immediate) * 8});
        if (p.last) continue;
        std::vector<Follower> next;
        if (vu::is_register_jump(i.lower)) {
            nodes_[n].open = true;
            for (const uint32_t to : landings(i)) next.push_back({Follower::landing, place({p.after, to, i.end})});
        } else if (const uint32_t to = vu::is_branch(i.lower) ? vu::branch_target(i, p.at, code_.bytes()) : on; vu::is_conditional(i.lower) && to != on) {
            next.push_back({Follower::taken, place({p.after, to, i.end})});
            next.push_back({Follower::not_taken, place({p.after, on, i.end})});
        } else {
            next.push_back({Follower::always, place({p.after, to, i.end})});
        }
        nodes_[n].next = std::move(next);
    }
}

std::vector<uint32_t> Places::ends() const {
    std::set<uint32_t> found;
    for (const PlaceNode& n : nodes_) if (n.place.last) found.insert(n.place.after);
    return {found.begin(), found.end()};
}

bool Places::open() const {
    return std::any_of(nodes_.begin(), nodes_.end(), [](const PlaceNode& n) { return n.open || !n.known; });
}

// ---------------------------------------------------------------------------------------------------- how soon something is read
namespace {

void add(RegisterSet& to, const RegisterSet& more) {
    to.vf[0] |= more.vf[0];
    to.vf[1] |= more.vf[1];
    to.vi |= more.vi;
}
constexpr uint8_t later(uint8_t pairs) { return pairs < 254 ? uint8_t(pairs + 1) : uint8_t(255); }
bool same(const Ahead& a, const Ahead& b) {
    for (unsigned n = 0; n < 3; ++n) if (a.reads[n].vf[0] != b.reads[n].vf[0] || a.reads[n].vf[1] != b.reads[n].vf[1] || a.reads[n].vi != b.reads[n].vi) return false;
    return a.mac == b.mac && a.status == b.status && a.clip == b.clip && a.q == b.q && a.p == b.p && a.end == b.end && a.chains == b.chains;
}

// Of a pair, from what may follow it
Ahead ahead_of(const Instruction& i, bool last, const Ahead& next) {
    Ahead a;
    for (unsigned n = 0; n < 3; ++n) {
        a.reads[n] = i.reads;
        if (n) add(a.reads[n], next.reads[n - 1]);
    }
    a.mac = reads_mac(i.lower) ? uint8_t(1) : later(next.mac);
    a.status = reads_status(i.lower) ? uint8_t(1) : later(next.status);
    a.clip = reads_clip(i.lower) ? uint8_t(1) : later(next.clip);
    a.q = last || i.operand == Operand::q || i.waits_q || reads_status(i.lower) || i.lower == Lower::fsset ? uint8_t(1) : later(next.q);
    a.p = last || i.lower == Lower::mfp || i.waits_p ? uint8_t(1) : later(next.p);
    a.end = last ? uint8_t(1) : later(next.end);
    if (vu::is_conditional(i.lower)) a.chains = uint16_t(1u << i.ls | 1u << i.lt);
    else if (i.vi_written && i.vi_late) a.chains = uint16_t(next.chains & 1u << i.vi_written);
    return a;
}

}  // namespace

void Places::look_ahead() {
    // Every place asks those after it, which can be itself: until nobody has anything new. Distances only get shorter, sets only larger.
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t n = nodes_.size(); n-- > 0;) {
            PlaceNode& node = nodes_[n];
            Ahead ahead = kAnything;
            if (node.known) {
                Ahead next;
                if (node.open) next = kAnything;
                for (const Follower& w : node.next) {
                    const Ahead& a = nodes_[w.place].ahead;
                    for (unsigned k = 0; k < 3; ++k) add(next.reads[k], a.reads[k]);
                    next.mac = std::min(next.mac, a.mac);
                    next.status = std::min(next.status, a.status);
                    next.clip = std::min(next.clip, a.clip);
                    next.q = std::min(next.q, a.q);
                    next.p = std::min(next.p, a.p);
                    next.end = std::min(next.end, a.end);
                    next.chains |= a.chains;
                }
                ahead = ahead_of(code_.at(node.place.at), node.place.last, next);
            }
            if (same(ahead, node.ahead)) continue;
            node.ahead = ahead;
            changed = true;
        }
    }
}

}  // namespace nue::legacy::ps2::vu_recomp
