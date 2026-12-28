// Where a decoded function goes that is not in it (program.h): calls, tail calls, jumps under a condition, the end it runs over, entries of its tables.
#pragma once
#include "program.h"

#include <algorithm>
#include <utility>

namespace nue::x64recomp {

// visit(rva, step): the same place can come more than once. Addresses with no function there come too.
template <class Visitor>
void each_use(const Function& f, Visitor&& visit) {
    for (size_t i = 0; i < f.steps.size(); ++i) {
        const Step& s = f.steps[i];
        if (s.flow == Flow::Call || s.flow == Flow::TailCall || (s.flow == Flow::Branch && s.leaves)) visit(s.target, s);
        if (s.falls_through() && (i + 1 == f.steps.size() || f.steps[i + 1].rva != s.next()) && !f.at(s.next())) visit(s.next(), s);
    }
    for (const JumpTable& t : f.tables)
        if (const Step* s = f.at(t.jump))
            for (const uint64_t rva : t.targets)
                if (!f.at(rva)) visit(rva, *s);
}

// The other way round, for the whole image: who goes to a place.
class Users {
public:
    explicit Users(const Program& program) {
        for (const auto& [rva, f] : program.functions) each_use(f, [this, user = rva](uint64_t used, const Step&) { pairs_.push_back({used, user}); });
        std::sort(pairs_.begin(), pairs_.end());
        pairs_.erase(std::unique(pairs_.begin(), pairs_.end()), pairs_.end());
    }
    template <class Visitor>
    void each(uint64_t rva, Visitor&& visit) const {
        auto it = std::lower_bound(pairs_.begin(), pairs_.end(), std::pair<uint64_t, uint64_t>(rva, 0));
        for (; it != pairs_.end() && it->first == rva; ++it) visit(it->second);
    }

private:
    std::vector<std::pair<uint64_t, uint64_t>> pairs_;
};

inline const JumpTable* table_of(const Function& f, uint64_t jump) {
    for (const JumpTable& t : f.tables)
        if (t.jump == jump) return &t;
    return nullptr;
}

}  // namespace nue::x64recomp
