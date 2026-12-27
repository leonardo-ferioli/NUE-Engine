#include "analyse/jumps.hpp"

#include "analyse/shapes.hpp"

#include <algorithm>
#include <span>

namespace nue::legacy::ppc::tool::analysis {
namespace {
constexpr uint32_t kMost = 8192;                        // entries: the largest tables are those of interpreters inside games
constexpr uint32_t kNear = 0x1000, kRun = 64;           // a row of instructions that somebody jumps into: how far away it may lie, and how long it may be

class Reader {
public:
    Reader(const JumpAt& where, const State& s) : w_(where), s_(s), ctr_(s.v[kCtr]) {}

    Jump read() const {
        const Jump j = from_ctr();
        if (j.what == Jump::Switch || !j.functions.empty()) return j;
        const Jump behind = table_behind();
        return behind.what == Jump::Switch ? behind : j;
    }

private:
    Jump from_ctr() const {
        if (ctr_.kind == Value::Entry) return from_table();
        if (ctr_.kind == Value::Index && ctr_.add != 0 && w_.code.has(ctr_.add & ~3u)) return from_place();
        Jump j;
        if (ctr_.kind == Value::Number && !ctr_.presumed) {
            if (inside(ctr_.add)) return by_address({ctr_.add});
            if (w_.code.has(ctr_.add)) j.functions.push_back(ctr_.add);
            j.what = Jump::Leaves;
            return j;
        }
        // A pointer. With a frame of its own the function cannot go away for good, so it jumps to a place inside.
        if (!w_.machine.has_frame(s_)) j.what = Jump::Leaves;
        return j;
    }

    bool instruction(uint32_t address) const { return w_.code.has(address) && w_.code.op(address) != Op::invalid && !w_.code.is(address, kTable); }
    bool inside(uint32_t address) const { return address - w_.start < w_.end - w_.start && instruction(address); }
    bool elsewhere(uint32_t address) const {                                    // another function, as far as can be told
        if (w_.unit.external(address)) return true;
        return instruction(address) && (w_.code.is(address, kStart | kCalled) || (prologue(w_.code, address) && placed_like_a_start(w_.code, address)));
    }
    bool bounded() const { return ctr_.checked && ctr_.low >= 0 && uint32_t(ctr_.high) < kMost; }

    // The register that has the number the table was read with: the switch looks at it. 32: none has it any more.
    uint32_t index_register() const {
        for (uint32_t n = 0; n < 32; ++n) {
            const Value& v = s_.v[n];
            if (v.kind == Value::Index && v.symbol == ctr_.symbol && v.bias == ctr_.bias && v.shift == 0 && v.add == 0) return n;
        }
        return 32;
    }
    Jump by_address(std::vector<uint32_t> labels) const {
        std::sort(labels.begin(), labels.end());
        labels.erase(std::unique(labels.begin(), labels.end()), labels.end());
        Jump j;
        j.what = Jump::Switch;
        j.table = {w_.at, 32, std::move(labels)};
        return j;
    }
    Jump by_index(std::vector<uint32_t> labels) const {
        const uint32_t reg = index_register();
        if (reg == 32) return by_address(std::move(labels));
        Jump j;
        j.what = Jump::Switch;
        j.table = {w_.at, reg, std::move(labels)};
        return j;
    }

    struct Label { uint32_t address = 0; bool there = false, hole = false; };
    Label entry(uint32_t cell) const {
        Label l;
        const std::span<const uint8_t> bytes = w_.unit.program.bytes(cell, ctr_.width);
        if (bytes.empty()) return l;
        uint32_t raw = 0;
        for (const uint8_t b : bytes) raw = raw << 8 | b;
        if (ctr_.sign && ctr_.width == 1) raw = uint32_t(int32_t(int8_t(raw)));
        if (ctr_.sign && ctr_.width == 2) raw = uint32_t(int32_t(int16_t(raw)));
        l.there = true;
        l.hole = raw == 0 && ctr_.width == 4;                                   // a number that the program never comes with: opcode 0 of an interpreter
        l.address = (raw << ctr_.shift) + ctr_.add;
        return l;
    }

    Jump from_table() const {
        const bool bounds = bounded();
        const uint32_t first = bounds ? uint32_t(ctr_.low) : 0;
        const uint32_t count = bounds ? uint32_t(ctr_.high) - first + 1 : ctr_.low >= 0 ? std::min(uint32_t(ctr_.high), kMost - 1) + 1 : kMost;
        const uint32_t table = ctr_.table + (first << ctr_.stride);
        std::vector<uint32_t> labels;
        bool holes = false, own = false;
        uint32_t used = 0, lowest = 0xFFFFFFFF;                                 // the first case behind a table is where the table ends
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t cell = table + (k << ctr_.stride);
            if (!bounds && (cell >= lowest || w_.code.is(cell, kReached))) break;
            const Label l = entry(cell);
            const bool in = l.there && !l.hole && inside(l.address), out = l.there && !l.hole && !in && elsewhere(l.address);
            if (l.hole && (bounds || (labels.empty() && k < 4))) { holes = true; continue; }
            if (!in && !(out && (bounds || !own))) {
                if (bounds) return {};
                break;
            }
            own = own || in;
            labels.push_back(l.address);
            used = k + 1;
            if (l.address > table) lowest = std::min(lowest, l.address);
        }
        if (labels.empty() || (!bounds && labels.size() < 2)) return {};
        if (bounds && lowest - table < used << ctr_.stride) return {};          // a label in the middle of the table
        if (!own) {                                                             // a table of functions, one of which ends this one
            Jump j;
            j.functions = std::move(labels);
            if (!w_.machine.has_frame(s_)) j.what = Jump::Leaves;
            return j;
        }
        // By its number only where the table is certain: another one, put into a variable while the game runs, has other labels, and that shows in the address.
        Jump j = bounds && !holes && first == 0 && !ctr_.presumed ? by_index(std::move(labels)) : by_address(std::move(labels));
        j.place = table;
        j.bytes = used << ctr_.stride;
        return j;
    }

    // GCC's table of distances stands right behind its bctr, and shows what it is: every entry leads to an instruction of the function, and it ends where the first case
    // begins. So it is found as well when nobody knows where its address came from: from another TOC, or out of a function.
    Jump table_behind() const {
        const uint32_t table = w_.at + 4;
        std::vector<uint32_t> labels;
        uint32_t cell = table, lowest = 0xFFFFFFFF;
        for (; cell < lowest; cell += 4) {
            const uint32_t distance = w_.code.word(cell), to = table + distance;
            if (distance == 0 || w_.code.is(cell, kReached) || !inside(to) || labels.size() >= kMost) return {};
            labels.push_back(to);
            if (to > table) lowest = std::min(lowest, to);
        }
        if (cell != lowest || labels.size() < 2) return {};
        Jump j = by_address(std::move(labels));
        j.place = table;
        j.bytes = cell - table;
        return j;
    }

    Jump from_place() const {
        const uint32_t base = ctr_.add;
        std::vector<uint32_t> labels;
        if (bounded()) {
            for (uint32_t k = uint32_t(ctr_.low); k <= uint32_t(ctr_.high); ++k) {
                const uint32_t to = base + (k << ctr_.shift);
                if (to & 3) continue;                                           // the number counts bytes
                if (!inside(to)) return {};
                labels.push_back(to);
            }
            if (labels.empty()) return {};
            return ctr_.low == 0 && ctr_.shift >= 2 && !ctr_.presumed ? by_index(std::move(labels)) : by_address(std::move(labels));
        }
        const Insn head = w_.code.at(base);
        const uint32_t step = std::max(4u, 1u << ctr_.shift);
        if (head.op == Op::b && !head.link() && step == 4) {                    // a row of `b`, and perhaps the last case right behind it
            uint32_t to = base;
            while (inside(to) && w_.code.op(to) == Op::b && !w_.code.at(to).link() && labels.size() < kMost) { labels.push_back(to); to += 4; }
            if (inside(to)) labels.push_back(to);
            return labels.empty() ? Jump{} : by_address(std::move(labels));
        }
        // memset and its like jump into the middle of a run of stores.
        if (base - w_.at > kNear && w_.at - base > kNear) return {};
        for (uint32_t to = base; labels.size() < kRun && inside(to); to += 4) {
            if ((to - base) % step == 0) labels.push_back(to);
            if (ends(w_.code.at(to))) return by_address(std::move(labels));
        }
        return {};
    }

    const JumpAt& w_;
    const State& s_;
    const Value& ctr_;
};
}  // namespace

bool same(const Jump& a, const Jump& b) {
    return a.what == b.what && a.table.reg == b.table.reg && a.table.labels == b.table.labels && a.functions == b.functions && a.place == b.place && a.bytes == b.bytes;
}

Jump read_jump(const JumpAt& where, const State& s) { return Reader(where, s).read(); }

}  // namespace nue::legacy::ppc::tool::analysis
