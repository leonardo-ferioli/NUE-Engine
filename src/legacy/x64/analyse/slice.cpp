// Where values come from and what they can be (slice.h). How large they can be: slice_bounds.cpp.
#include "slice.h"

#include <algorithm>
#include <utility>

namespace nue::x64recomp {
namespace {

// The registers a call may change: rax rcx rdx r8 to r11, and in the System V convention rsi and rdi.
constexpr uint16_t kChangedByCallWin64 = 0x0F07, kChangedByCallSysV = 0x0FC7;
constexpr unsigned kDeepest = 12;                      // moves followed from one register to the next

// Its number in the order of the encoding, -1: not a general register. `second`: ah, ch, dh or bh.
int general_number(ZydisRegister r, bool& second) {
    second = r >= ZYDIS_REGISTER_AH && r <= ZYDIS_REGISTER_BH;
    if (r >= ZYDIS_REGISTER_AL && r <= ZYDIS_REGISTER_BL) return r - ZYDIS_REGISTER_AL;
    if (second) return r - ZYDIS_REGISTER_AH;
    if (r >= ZYDIS_REGISTER_SPL && r <= ZYDIS_REGISTER_R15B) return r - ZYDIS_REGISTER_SPL + 4;
    if (r >= ZYDIS_REGISTER_AX && r <= ZYDIS_REGISTER_R15W) return r - ZYDIS_REGISTER_AX;
    if (r >= ZYDIS_REGISTER_EAX && r <= ZYDIS_REGISTER_R15D) return r - ZYDIS_REGISTER_EAX;
    if (r >= ZYDIS_REGISTER_RAX && r <= ZYDIS_REGISTER_R15) return r - ZYDIS_REGISTER_RAX;
    return -1;
}

bool overlap(const Place& a, const Place& b) { return a.displacement < b.displacement + b.bits / 8 && b.displacement < a.displacement + a.bits / 8; }

bool on_stack(const Place& p) { return p.number == 4 || p.number == 5; }           // rsp or rbp

}  // namespace

Place place_of(ZydisRegister general) {
    bool second = false;
    const int number = general_number(general, second);
    Place p;
    if (number < 0 || second) return p;
    p.kind = Place::Register;
    p.number = static_cast<uint8_t>(number);
    p.bits = static_cast<uint16_t>(ZydisRegisterGetWidth(ZYDIS_MACHINE_MODE_LONG_64, general));
    return p;
}

Place place_of(const Decoded& code, unsigned operand) {
    Place p;
    if (operand >= code.info.operand_count) return p;
    const ZydisDecodedOperand& o = code.operands[operand];
    if (o.type == ZYDIS_OPERAND_TYPE_REGISTER) return place_of(o.reg.value);
    if (o.type != ZYDIS_OPERAND_TYPE_MEMORY || o.mem.type != ZYDIS_MEMOP_TYPE_MEM || o.mem.index != ZYDIS_REGISTER_NONE) return p;
    if (o.mem.segment == ZYDIS_REGISTER_FS || o.mem.segment == ZYDIS_REGISTER_GS) return p;
    if (const uint64_t rva = target_of(code, operand); rva != kNone) {
        p.number = Place::kImage;
        p.displacement = static_cast<int64_t>(rva);
    } else {
        const Place base = place_of(o.mem.base);
        if (!base) return p;
        p.number = base.number;
        p.displacement = o.mem.disp.has_displacement ? o.mem.disp.value : 0;
    }
    p.kind = Place::Memory;
    p.bits = o.size;
    return p;
}

Slice::Slice(const Program& program, const Function& function)
    : program_(program), function_(function), steps_(function.steps), first_(function.steps.size() + 1, 0), effects_(function.steps.size()),
      visited_(function.steps.size(), 0) {
    std::vector<std::pair<uint32_t, Edge>> all;        // to, from
    all.reserve(steps_.size() + steps_.size() / 4);
    const auto add = [&](size_t from, size_t to, bool jumped) {
        if (to != kNoStep) all.push_back({static_cast<uint32_t>(to), Edge{static_cast<uint32_t>(from), jumped}});
    };
    for (size_t i = 0; i < steps_.size(); ++i) {
        const Step& s = steps_[i];
        if (s.falls_through()) add(i, i + 1 < steps_.size() && steps_[i + 1].rva == s.next() ? i + 1 : index_of(s.next()), false);
        if (s.flow == Flow::Jump || s.flow == Flow::Branch) add(i, index_of(s.target), true);
    }
    for (const JumpTable& t : function.tables) {
        std::vector<uint64_t> targets = t.targets;
        std::sort(targets.begin(), targets.end());
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
        if (const size_t from = index_of(t.jump); from != kNoStep)
            for (const uint64_t rva : targets) add(from, index_of(rva), true);
    }
    for (const auto& [to, edge] : all) ++first_[to + 1];
    for (size_t i = 0; i < steps_.size(); ++i) first_[i + 1] += first_[i];
    edges_.resize(all.size());
    std::vector<uint32_t> place(first_.begin(), first_.end() - 1);
    for (const auto& [to, edge] : all) edges_[place[to]++] = edge;
}

size_t Slice::index_of(uint64_t rva) const {
    const Step* s = function_.at(rva);
    return s ? static_cast<size_t>(s - steps_.data()) : kNoStep;
}

const Slice::Effects& Slice::effects(size_t step) const {
    Effects& e = effects_[step];
    if (e.known) return e;
    e.known = true;
    const Step& s = steps_[step];
    if (s.flow == Flow::Call || s.flow == Flow::CallIndirect) {                    // rsp is back where it was
        e.registers = program_.image.abi == Abi::Win64 ? kChangedByCallWin64 : kChangedByCallSysV;
        e.flags = e.memory = e.call = true;
        return e;
    }
    const Decoded d = code(step);
    for (unsigned i = 0; i < d.info.operand_count; ++i) {
        const ZydisDecodedOperand& o = d.operands[i];
        if (!(o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
        if (o.type == ZYDIS_OPERAND_TYPE_MEMORY) e.memory = true;
        if (o.type != ZYDIS_OPERAND_TYPE_REGISTER) continue;
        bool second = false;
        if (const int number = general_number(o.reg.value, second); number >= 0) e.registers = static_cast<uint16_t>(e.registers | 1u << number);
    }
    if (d.info.meta.category == ZYDIS_CATEGORY_SYSCALL) { e.registers |= kChangedByCallSysV; e.memory = true; }
    e.flags = (d.flags_written() & kStatusFlags) != 0;
    return e;
}

bool Slice::writes(size_t step, const Place& place) const {
    const Effects& e = effects(step);
    if (place.kind == Place::Register) return (e.registers >> place.number & 1) != 0;
    if (place.number < 16 && (e.registers >> place.number & 1)) return true;       // from here on it names another word
    if (!e.memory) return false;
    if (e.call) return !on_stack(place);                                           // nobody else knows where a register was saved
    const Decoded d = code(step);
    for (unsigned i = 0; i < d.info.operand_count; ++i) {
        if (d.operands[i].type != ZYDIS_OPERAND_TYPE_MEMORY || !(d.operands[i].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
        const Place to = place_of(d, i);
        if (to && to.number == place.number) { if (overlap(to, place)) return true; continue; }
        if (on_stack(place)) continue;                                             // a store through a pointer: not into a saved register
        if (!to || !on_stack(to)) return true;
    }
    return false;
}

// False: on one of the ways the value comes from outside the function, or there is too much to look at.
bool Slice::writers(const Place& place, size_t step, std::vector<size_t>& out) const {
    out.clear();
    ++search_;
    std::vector<size_t> open{step};
    while (!open.empty()) {
        if (work_ == 0) return false;
        --work_;
        const size_t at = open.back();
        open.pop_back();
        if (first_[at] == first_[at + 1] || steps_[at].rva == function_.rva) return false;
        for (uint32_t e = first_[at]; e != first_[at + 1]; ++e) {
            const size_t from = edges_[e].from;
            if (writes(from, place)) {
                if (std::find(out.begin(), out.end(), from) != out.end()) continue;
                if (out.size() == 16) return false;
                out.push_back(from);
            } else if (visited_[from] != search_) {
                visited_[from] = search_;
                open.push_back(from);
            }
        }
    }
    return !out.empty();
}

size_t Slice::writer_of(const Place& place, size_t step) const {
    std::vector<size_t> found;
    return writers(place, step, found) && found.size() == 1 ? found[0] : kNoStep;
}

size_t Slice::maker_of(Place& place, size_t step) const {
    for (unsigned i = 0; i < kDeepest && place; ++i) {
        const size_t writer = writer_of(place, step);
        if (writer == kNoStep) return kNoStep;
        const Place from = copied_from(writer, place);
        if (!from) return writer;
        place = from;
        step = writer;
    }
    return kNoStep;
}

// `since` is on every way to `step`: whether nothing writes `place` from there on.
bool Slice::unchanged(const Place& place, size_t since, size_t step) const {
    if (writes(since, place)) return false;
    ++search_;
    std::vector<size_t> open{step};
    while (!open.empty()) {
        if (work_ == 0) return false;
        --work_;
        const size_t at = open.back();
        open.pop_back();
        if (first_[at] == first_[at + 1] || steps_[at].rva == function_.rva) return false;
        for (uint32_t e = first_[at]; e != first_[at + 1]; ++e) {
            const size_t from = edges_[e].from;
            if (from == since || visited_[from] == search_) continue;
            if (writes(from, place)) return false;
            visited_[from] = search_;
            open.push_back(from);
        }
    }
    return true;
}

// Whether both hold the same value at `step`, as far as the narrower one goes: one is a copy of the other, or both are copies of a third.
bool Slice::same_value(Place a, Place b, size_t step) const {
    for (unsigned i = 0; i < 2 * kDeepest; ++i) {
        if (a.same(b)) return true;
        bool moved = false;
        for (Place* p : {&a, &b}) {
            const size_t writer = writer_of(*p, step);
            if (writer == kNoStep) continue;
            const Place from = copied_from(writer, *p);
            if (!from || !unchanged(from, writer, step)) continue;
            *p = from;
            moved = true;
            break;
        }
        if (!moved) return false;
    }
    return false;
}

Place Slice::copied_from(size_t writer, const Place& place) const {
    const Decoded d = code(writer);
    if (d.is(ZYDIS_MNEMONIC_CDQE) || d.is(ZYDIS_MNEMONIC_CWDE)) {                  // rax from eax, eax from ax
        Place from = place;
        from.bits = std::min<uint16_t>(place.bits, d.is(ZYDIS_MNEMONIC_CDQE) ? 32 : 16);
        return place.kind == Place::Register && place.number == 0 ? from : Place{};
    }
    const Place to = place_of(d, 0);
    if (!to || !to.same(place)) return {};
    // 8 and 16 bits leave the rest of the register as it was; a store writes what it writes.
    if (place.bits > to.bits && (to.kind == Place::Memory || to.bits < 32)) return {};
    Place from;
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_MOV: case ZYDIS_MNEMONIC_MOVZX: case ZYDIS_MNEMONIC_MOVSX: case ZYDIS_MNEMONIC_MOVSXD: from = place_of(d, 1); break;
    case ZYDIS_MNEMONIC_LEA: {
        const ZydisDecodedOperandMem& m = d.operands[1].mem;
        if (m.index == ZYDIS_REGISTER_NONE && (!m.disp.has_displacement || m.disp.value == 0)) from = place_of(m.base);
        break;
    }
    default: break;
    }
    from.bits = std::min({from.bits, to.bits, place.bits});
    return from;
}

uint64_t Slice::address(const Place& place, size_t step, unsigned depth) const {
    std::vector<size_t> found;
    if (depth == kDeepest || !place || !writers(place, step, found)) return kNone;
    uint64_t result = kNone;
    for (const size_t w : found) {
        const uint64_t v = address_written(place, w, depth);
        if (v == kNone || (result != kNone && v != result)) return kNone;
        result = v;
    }
    return result;
}

uint64_t Slice::address_written(const Place& place, size_t writer, unsigned depth) const {
    if (const Place from = copied_from(writer, place)) return address(from, writer, depth + 1);
    const Decoded d = code(writer);
    if (!place_of(d, 0).same(place) || d.operands[0].size < 32) return kNone;
    const Image& image = program_.image;
    const ZydisDecodedOperand& source = d.operands[1];
    const auto in_file = [&](uint64_t address) { const uint64_t rva = address - image.preferred_base; return image.inside(rva) ? rva : kNone; };
    switch (d.info.mnemonic) {
    case ZYDIS_MNEMONIC_LEA: {
        if (const uint64_t named = target_of(d, 1); named != kNone) return named;
        if (source.mem.index != ZYDIS_REGISTER_NONE) return kNone;
        const uint64_t distance = source.mem.disp.has_displacement ? static_cast<uint64_t>(source.mem.disp.value) : 0;
        if (source.mem.base == ZYDIS_REGISTER_NONE) return in_file(distance);
        const uint64_t base = address(place_of(source.mem.base), writer, depth + 1);
        return base == kNone ? kNone : base + distance;
    }
    case ZYDIS_MNEMONIC_MOV: return source.type == ZYDIS_OPERAND_TYPE_IMMEDIATE ? in_file(source.imm.value.u) : kNone;
    case ZYDIS_MNEMONIC_ADD: case ZYDIS_MNEMONIC_SUB: {
        if (source.type != ZYDIS_OPERAND_TYPE_IMMEDIATE) return kNone;
        const uint64_t base = address(place, writer, depth + 1);
        if (base == kNone) return kNone;
        return d.is(ZYDIS_MNEMONIC_ADD) ? base + source.imm.value.u : base - source.imm.value.u;
    }
    default: return kNone;
    }
}

std::optional<uint64_t> Slice::number(const Place& place, size_t step, unsigned depth) const {
    if (depth == kDeepest || !place) return std::nullopt;
    const size_t writer = writer_of(place, step);
    if (writer == kNoStep) return std::nullopt;
    if (const Place from = copied_from(writer, place)) return number(from, writer, depth + 1);
    const Decoded d = code(writer);
    const Place to = place_of(d, 0);
    if (!to.same(place) || (to.bits < 32 && place.bits > to.bits)) return std::nullopt;
    const unsigned bits = std::min(to.bits, place.bits);
    const uint64_t mask = bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1;
    if (d.is(ZYDIS_MNEMONIC_MOV) && d.operands[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) return d.operands[1].imm.value.u & mask;
    if ((d.is(ZYDIS_MNEMONIC_XOR) || d.is(ZYDIS_MNEMONIC_SUB)) && place_of(d, 1).same(to)) return 0;
    return std::nullopt;
}

}  // namespace nue::x64recomp
