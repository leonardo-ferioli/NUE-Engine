// Switches: the indirect jumps that go through a table (program.h). What the configuration lists comes first and is believed.
//
// From the jump backwards (slice.h): the instruction that adds a base to an entry, the load of the entry, the table's address, the index. The number of
// entries is what the checks on the index allow. Where none can be found the table is read for as long as its entries land in the function and nothing else
// begins there.
#include "slice.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>

namespace nue::x64recomp {
namespace {

constexpr uint64_t kMostEntries = 1u << 16;

// A jump through a table as the code writes it.
struct Dispatch {
    JumpTable table;                 // without targets
    Place index;                     // which entry, at `load`
    size_t load = Slice::kNoStep;
    unsigned entry_bytes = 4;
};

// [base + index * scale + displacement] with a base that is known: `address` is where element 0 is.
struct Element { uint64_t address = kNone; Place index; };

class Finder {
public:
    Finder(Program& program, Function& function) : p_(program), f_(function), image_(program.image) {}

    std::vector<uint64_t> run() {
        std::vector<uint64_t> found;
        for (size_t i = 0; i < f_.steps.size(); ++i) {
            Step& s = f_.steps[i];
            if (s.flow != Flow::Switch && (s.flow != Flow::TailIndirect || s.import)) continue;
            const auto at = std::find_if(f_.tables.begin(), f_.tables.end(), [&](const JumpTable& t) { return t.jump == s.rva; });
            JumpTable* known = at == f_.tables.end() ? nullptr : &*at;
            std::optional<JumpTable> t = listed(s.rva, known);
            if (!t) t = read(i, known);
            if (!t || t->targets.empty()) continue;
            if (known && t->targets.size() <= known->targets.size()) { known->bounded = known->bounded && t->bounded; continue; }
            found.insert(found.end(), t->targets.begin(), t->targets.end());
            s.flow = Flow::Switch;
            if (known) *known = std::move(*t); else f_.tables.push_back(std::move(*t));
        }
        std::sort(found.begin(), found.end());
        found.erase(std::unique(found.begin(), found.end()), found.end());
        return found;
    }

    // The jump adds something to a number that it loads from a table, so it is a switch, and it was not followed.
    bool reads_entry(size_t jump) {
        const Decoded d = slice().code(jump);
        Place to = place_of(d, 0);
        if (to.kind != Place::Register) return false;
        const size_t maker = slice().maker_of(to, jump);
        if (maker == Slice::kNoStep) return false;
        const Decoded m = slice().code(maker);
        Place parts[2];
        if (!summands(m, parts)) return false;
        for (Place p : parts) {
            const size_t load = slice().maker_of(p, maker);
            if (load != Slice::kNoStep && loads_entry(slice().code(load))) return true;
        }
        return false;
    }

private:
    Slice& slice() { if (!slice_) slice_ = std::make_unique<Slice>(p_, f_); return *slice_; }

    static bool loads_entry(const Decoded& d) {
        return (d.is(ZYDIS_MNEMONIC_MOVSXD) || d.is(ZYDIS_MNEMONIC_MOV)) && d.operands[1].type == ZYDIS_OPERAND_TYPE_MEMORY && d.operands[1].size == 32 &&
               d.operands[1].mem.index != ZYDIS_REGISTER_NONE && d.operands[1].mem.scale == 4;
    }

    // The two registers whose sum an instruction puts into its first operand.
    static bool summands(const Decoded& d, Place (&parts)[2]) {
        const ZydisDecodedOperandMem& m = d.operands[1].mem;
        if (d.is(ZYDIS_MNEMONIC_ADD)) { parts[0] = place_of(d, 0); parts[1] = place_of(d, 1); }
        else if (d.is(ZYDIS_MNEMONIC_LEA) && m.scale <= 1) { parts[0] = place_of(m.base); parts[1] = place_of(m.index); }
        return parts[0].kind == Place::Register && parts[1].kind == Place::Register;
    }

    // ---- what the configuration says
    std::optional<JumpTable> listed(uint64_t jump, const JumpTable* known) {
        const auto& manual = p_.config.jump_tables;
        const auto it = std::lower_bound(manual.begin(), manual.end(), jump, [](const ManualJumpTable& m, uint64_t v) { return m.jump < v; });
        if (it == manual.end() || it->jump != jump) return std::nullopt;
        if (known) return *known;
        JumpTable t;
        t.jump = jump;
        t.table = it->table;
        t.bounded = true;
        t.kind = it->kind == "absolute" ? JumpTable::Absolute64 : it->kind == "image" ? JumpTable::ImageRelative32 : JumpTable::Relative32;
        const unsigned bytes = t.kind == JumpTable::Absolute64 ? 8 : 4;
        for (uint32_t i = 0; i < it->count; ++i) {
            const uint64_t target = entry(t, i);
            if (image_.executable(target)) t.targets.push_back(target);
            else p_.problem_in(f_, jump, "entry %u of the jump table in the configuration is not code", i);
        }
        if (image_.executable(t.table)) p_.add_data(t.table, t.table + uint64_t(bytes) * it->count);
        return t;
    }

    // ---- what the code says
    std::optional<Element> element(const Decoded& d, unsigned operand, size_t step, unsigned scale) {
        const ZydisDecodedOperandMem& m = d.operands[operand].mem;
        const uint64_t distance = m.disp.has_displacement ? static_cast<uint64_t>(m.disp.value) : 0;
        const Place base = place_of(m.base), index = place_of(m.index);
        if (!index || m.scale != scale || m.segment == ZYDIS_REGISTER_FS || m.segment == ZYDIS_REGISTER_GS) return std::nullopt;
        Element e;
        e.index = index;
        if (!base) {
            if (m.base != ZYDIS_REGISTER_NONE) return std::nullopt;
            e.address = distance - image_.preferred_base;
        } else {
            uint64_t start = slice().address(base, step);
            if (start == kNone && scale == 1) { start = slice().address(index, step); e.index = base; }        // with bytes either can be the table
            if (start == kNone) return std::nullopt;
            e.address = start + distance;
        }
        return image_.inside(e.address) ? std::optional<Element>(e) : std::nullopt;
    }

    std::optional<Dispatch> absolute(const Decoded& d, unsigned operand, size_t step) {
        if (d.operands[operand].size != 64) return std::nullopt;
        const auto e = element(d, operand, step, 8);
        if (!e) return std::nullopt;
        Dispatch x;
        x.table.kind = JumpTable::Absolute64;
        x.table.table = e->address;
        x.index = e->index;
        x.load = step;
        x.entry_bytes = 8;
        return x;
    }

    std::optional<Dispatch> relative(Place entry_at, const Place& base, uint64_t distance, size_t sum) {
        const size_t load = slice().maker_of(entry_at, sum);
        if (load == Slice::kNoStep) return std::nullopt;
        const Decoded d = slice().code(load);
        if (!loads_entry(d)) return std::nullopt;
        const auto e = element(d, 1, load, 4);
        const uint64_t start = slice().address(base, sum);
        if (!e || start == kNone) return std::nullopt;
        Dispatch x;
        const uint64_t to = start + distance;
        x.table.table = e->address;
        x.table.kind = to == 0 && e->address != 0 ? JumpTable::ImageRelative32 : JumpTable::Relative32;
        if (x.table.kind == JumpTable::Relative32 && to != e->address) x.table.base = to;
        x.index = e->index;
        x.load = load;
        return x;
    }

    std::optional<Dispatch> dispatch(size_t jump) {
        const Decoded d = slice().code(jump);
        if (d.operands[0].type == ZYDIS_OPERAND_TYPE_MEMORY) return absolute(d, 0, jump);
        Place to = place_of(d, 0);
        const size_t maker = slice().maker_of(to, jump);
        if (maker == Slice::kNoStep) return std::nullopt;
        const Decoded m = slice().code(maker);
        if (m.is(ZYDIS_MNEMONIC_MOV) && m.operands[1].type == ZYDIS_OPERAND_TYPE_MEMORY) return absolute(m, 1, maker);
        Place parts[2];
        if (!summands(m, parts)) return std::nullopt;
        const uint64_t distance = m.is(ZYDIS_MNEMONIC_LEA) && m.operands[1].mem.disp.has_displacement ? static_cast<uint64_t>(m.operands[1].mem.disp.value) : 0;
        if (auto x = relative(parts[0], parts[1], distance, maker)) return x;
        return relative(parts[1], parts[0], distance, maker);
    }

    // The index comes from a table of bytes: the number of entries is the largest byte and one. False: there is no such table, or nobody knows how long it is.
    bool two_levels(Dispatch& x, uint64_t& entries) {
        Place index = x.index;
        const size_t load = slice().maker_of(index, x.load);
        if (load == Slice::kNoStep) return false;
        const Decoded d = slice().code(load);
        if (!d.is(ZYDIS_MNEMONIC_MOVZX) || d.operands[1].type != ZYDIS_OPERAND_TYPE_MEMORY || d.operands[1].size != 8) return false;
        const auto e = element(d, 1, load, 1);
        if (!e || image_.writable(e->address)) return false;
        x.table.index_table = e->address;
        const Bound b = slice().bound(e->index, load);
        if (!b.known || !b.checked || b.most >= kMostEntries || !image_.inside(e->address, b.most + 1)) return false;
        const uint8_t* bytes = image_.memory.data() + e->address;
        entries = uint64_t(*std::max_element(bytes, bytes + b.most + 1)) + 1;
        if (image_.executable(e->address)) p_.add_data(e->address, e->address + b.most + 1);
        return true;
    }

    uint64_t entry(const JumpTable& t, uint64_t i) const {
        if (t.kind == JumpTable::Absolute64) {
            const uint64_t slot = t.table + 8 * i;
            const auto it = std::lower_bound(image_.pointers.begin(), image_.pointers.end(), slot, [](const PointerSlot& p, uint64_t v) { return p.slot < v; });
            if (it != image_.pointers.end() && it->slot == slot) return it->target;
            uint64_t word = 0;
            return image_.read(slot, word) ? word - image_.preferred_base : kNone;
        }
        uint32_t word = 0;
        if (!image_.read(t.table + 4 * i, word)) return kNone;
        if (t.kind == JumpTable::ImageRelative32) return word;
        return (t.base == kNone ? t.table : t.base) + static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(word)));
    }

    // The instruction of the function that has this byte.
    const Step* step_over(uint64_t rva) const {
        const auto it = std::upper_bound(f_.steps.begin(), f_.steps.end(), rva, [](uint64_t v, const Step& s) { return v < s.rva; });
        return it != f_.steps.begin() && rva < std::prev(it)->next() ? &*std::prev(it) : nullptr;
    }

    // For a table without a check: whether these bytes are known to be something else.
    bool taken(uint64_t slot, unsigned bytes) const {
        if (!image_.executable(slot)) return false;
        for (uint64_t at = slot; at < slot + bytes; ++at)
            if ((p_.code.at(at) & (CodeMap::kStart | CodeMap::kInside)) || step_over(at)) return true;
        return false;
    }

    bool begins_another(const JumpTable& t, uint64_t slot) const {
        const auto it = std::lower_bound(p_.data_in_code.begin(), p_.data_in_code.end(), slot, [](const Extent& e, uint64_t v) { return e.begin < v; });
        if (it != p_.data_in_code.end() && it->begin == slot) return true;
        if (slot == t.index_table) return true;
        for (const JumpTable& o : f_.tables)
            if (o.jump != t.jump && (o.table == slot || o.index_table == slot)) return true;
        return false;
    }

    // And whether a jump there can be meant.
    bool plausible(uint64_t target) const {
        if (!image_.executable(target) || !covers(p_, f_, target) || p_.is_data(target)) return false;
        if ((p_.code.at(target) & (CodeMap::kStart | CodeMap::kInside)) == CodeMap::kInside) return false;
        if (const Step* s = step_over(target); s && s->rva != target) return false;
        Decoded d;
        return decode(image_, target, d);
    }

    std::optional<JumpTable> read(size_t jump, const JumpTable* known) {
        auto x = dispatch(jump);
        std::optional<JumpTable> kept;
        if (known) { kept = *known; kept->bounded = false; }
        if (!x) return kept;                                               // one more way to the jump was found, and on that one it cannot be followed
        JumpTable& t = x->table;
        t.jump = f_.steps[jump].rva;
        const Bound b = slice().bound(x->index, x->load);
        t.bounded = b.known && b.checked && b.most < kMostEntries;
        uint64_t entries = b.known && b.most < kMostEntries ? b.most + 1 : kMostEntries, by_bytes = 0;
        if (two_levels(*x, by_bytes)) { t.bounded = true; entries = std::min(entries, by_bytes); }
        t.bounded = t.bounded && image_.inside(t.table, entries * x->entry_bytes);
        uint64_t count = 0, first_target = kNone;
        bool told = known != nullptr;
        for (; count < entries; ++count) {
            const uint64_t slot = t.table + count * x->entry_bytes, target = entry(t, count);
            if (t.bounded) {
                if (image_.executable(target)) { t.targets.push_back(target); continue; }
                if (!told) p_.problem_in(f_, t.jump, "entry %llu of the jump table at %llx is not code", static_cast<unsigned long long>(count),
                                         static_cast<unsigned long long>(t.table));
                told = true;
                continue;
            }
            if (target == kNone || slot + x->entry_bytes > first_target || !plausible(target)) break;
            if (taken(slot, x->entry_bytes) || (count != 0 && begins_another(t, slot))) break;
            if (target >= t.table) first_target = std::min(first_target, target);       // the code of the first case often stands right behind the table
            t.targets.push_back(target);
        }
        if (known && t.targets.size() < known->targets.size()) return kept;
        if (!t.targets.empty() && image_.executable(t.table)) p_.add_data(t.table, t.table + count * x->entry_bytes);
        return t;
    }

    Program& p_;
    Function& f_;
    const Image& image_;
    std::unique_ptr<Slice> slice_;
};

}  // namespace

std::vector<uint64_t> find_jump_tables(Program& program, Function& function) { return Finder(program, function).run(); }

void report_unknown_switches(Program& program, Function& function) {
    Finder finder(program, function);
    for (size_t i = 0; i < function.steps.size(); ++i) {
        const Step& s = function.steps[i];
        if (s.flow == Flow::TailIndirect && !s.import && finder.reads_entry(i))
            program.problem_in(function, s.rva, "a switch whose table was not found: add it to the configuration (jump_tables)");
    }
}

}  // namespace nue::x64recomp
