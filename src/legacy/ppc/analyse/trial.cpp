#include "analyse/explore.hpp"
#include "analyse/shapes.hpp"

#include <algorithm>
#include <unordered_set>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr size_t kEnough = 4096;                        // instructions that hold together: it is code, and following it all would be done twice
}  // namespace

Trial try_function(const Explorer& e, uint32_t start) {
    const Code& code = e.code;
    const Unit& unit = e.unit;
    const bool framed = prologue(code, start);
    std::unordered_set<uint32_t> seen;
    std::vector<uint32_t> stack{start};
    uint32_t end = start;
    bool returns = false;
    const auto fits = [&](uint32_t to) { return unit.external(to) || (code.op(to) != Op::invalid && (to & 3) == 0 && !code.is(to, kTable)); };
    while (!stack.empty()) {
        const uint32_t from = stack.back();
        stack.pop_back();
        bool called = false;                                                    // the last instruction was a call: one that does not come back may end a function
        for (uint32_t at = from;; at += 4) {
            if (at != start && code.is(at, kReached | kStart)) {                // somebody else's code: right to jump to, but data runs on into it just as well
                if (at == from || called || framed) break;
                return {};
            }
            if (code.op(at) == Op::invalid || code.is(at, kTable)) {
                if (called && framed) break;
                return {};
            }
            if (!seen.insert(at).second) break;
            end = std::max(end, at + 4);
            if (seen.size() >= kEnough) return {true, end};
            const Insn i = code.at(at);
            called = false;
            if (i.op == Op::b || i.op == Op::bc) {
                const bool known = !unit.linked.contains(at);
                const uint32_t to = known ? unit.branch_target(i) : 0;
                if (known && !fits(to)) return {};
                if (i.link()) called = to != at + 4;
                else if (!known || unit.external(to) || code.is(to, kStart | kCalled)) returns = true;                // to another function
                else stack.push_back(to);
            } else if (i.op == Op::bclr || i.op == Op::bcctr) {
                if (i.op == Op::bcctr && !(i.rd() & 4)) return {};              // no such instruction
                if (i.link()) called = true;
                else returns = true;
            } else if (i.op == Op::rfi || i.op == Op::rfid) returns = true;
            else if ((i.op == Op::tw || i.op == Op::twi) && i.rd() == 31) called = true;
            if (ends(i)) break;
        }
    }
    return {framed || returns, end};
}

}  // namespace nue::legacy::ppc::tool::analysis
