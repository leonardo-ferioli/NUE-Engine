// Functions that no call and no table of the image names (program.h): their addresses are in data or are put into a register, or nothing at all speaks of
// them and they stand between functions of the unwind data. Each is tried first: what does not read as a function from its start to all of its ends is none.
//
// One at a time, each decoded before the next is looked at: what a function turned out to occupy cannot be the start of another.
#include "program.h"

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace nue::x64recomp {
namespace {

constexpr size_t kTried = 4096;              // instructions of a candidate that are read before it is believed

class Guesser {
public:
    explicit Guesser(Program& program) : p_(program), image_(program.image) {}

    void run() {
        pointers();
        for (size_t before = ~size_t(0); before != p_.addresses_taken.size();) {      // what is found can name more
            before = p_.addresses_taken.size();
            addresses();
        }
        gaps();
        addresses();
    }

private:
    // ---- where a candidate comes from
    void pointers() {
        std::vector<uint64_t> targets;
        for (const PointerSlot& s : image_.pointers)
            if (!p_.is_data(s.slot)) targets.push_back(s.target);
        if (image_.pointers.empty() && image_.preferred_base != 0)                     // an image that works at one address only has no list of its pointers
            for (const Section& s : image_.sections) {
                if (s.execute) continue;
                uint64_t value = 0;
                for (uint64_t at = (s.rva + 7) & ~uint64_t(7); at + 8 <= s.rva + s.size && image_.read(at, value); at += 8)
                    if (value > image_.preferred_base && image_.executable(value - image_.preferred_base)) targets.push_back(value - image_.preferred_base);
            }
        consider(targets);
    }

    void addresses() {
        std::vector<uint64_t> targets;
        targets.reserve(p_.addresses_taken.size());
        for (const Program::TakenAddress& a : p_.addresses_taken) targets.push_back(a.target);
        consider(targets);
    }

    void consider(std::vector<uint64_t>& targets) {
        std::sort(targets.begin(), targets.end());
        targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
        for (const uint64_t rva : targets) try_one(rva, Origin::Pointer);
    }

    // Between two entries of the unwind data stands filler, or a function that needs no entry because it calls nothing and moves no register (Windows), or
    // one that was written by hand.
    void gaps() {
        if (image_.unwind.empty()) return;
        const bool all = image_.format == ImageFormat::Pe;
        uint64_t covered = 0;                                                          // the end of the entries so far: one can lie inside another
        std::vector<Extent> between;
        for (const UnwindFunction& u : image_.unwind) {
            if (u.extent.begin > covered && (covered != 0 || all)) between.push_back({covered, u.extent.begin});
            covered = std::max(covered, u.extent.end);
        }
        if (all) between.push_back({covered, image_.memory.size()});
        for (const Extent& e : between)
            for (const Section& s : image_.sections)
                if (s.execute) gap(std::max(e.begin, s.rva), std::min(e.end, s.rva + s.size));
    }

    void gap(uint64_t begin, uint64_t end) {
        Decoded d;
        for (uint64_t at = begin; at < end;) {
            uint8_t byte = 0;
            if (!image_.read(at, byte)) return;
            if (known(at) || p_.is_data(at) || byte == 0xCC || byte == 0x90 || byte == 0) { ++at; continue; }
            if (decode(image_, at, d) && is_filler(d)) { at = d.next(); continue; }
            if (!try_one(at, Origin::Guess)) at = (at | 15) + 1;
        }
    }

    // ---- what is asked of it
    bool known(uint64_t rva) const { return (p_.code.at(rva) & (CodeMap::kStart | CodeMap::kInside)) != 0; }
    static bool is_filler(const Decoded& d) { return d.info.meta.category == ZYDIS_CATEGORY_NOP || d.info.meta.category == ZYDIS_CATEGORY_WIDENOP; }

    bool try_one(uint64_t rva, Origin origin) {
        if (p_.functions.count(rva) || p_.dropped.count(rva) || !image_.executable(rva) || p_.is_data(rva) || unwind_at(image_, rva)) return false;
        const bool begins = has_prologue(rva);
        if (rva % 16 != 0 && !begins) return false;
        if (known(rva) && !(begins && rva % 16 == 0 && behind_a_call(rva))) return false;
        if (!reads_as_function(rva, origin)) return false;
        if (!add_function(p_, rva, origin)) return false;
        rebuild_functions(p_, {rva});
        return known(rva);
    }

    // It was read as what follows a call in another function, and no jump of that one goes there: the call does not come back, or the two functions touch.
    bool behind_a_call(uint64_t rva) const {
        const Function* f = owner_of(p_, rva);
        const Step* s = f ? f->at(rva) : nullptr;
        if (!s || s == f->steps.data() || std::binary_search(f->labels.begin(), f->labels.end(), rva)) return false;
        const Step& before = *(s - 1);
        return before.next() == rva && (before.flow == Flow::Call || before.flow == Flow::CallIndirect);
    }

    // The first bytes that compilers give a function; or a jump to an import, which stands anywhere.
    bool has_prologue(uint64_t rva) const {
        static constexpr struct { uint8_t length, bytes[4]; } kFirst[] = {
            {4, {0xF3, 0x0F, 0x1E, 0xFA}},                                             // endbr64
            {4, {0x55, 0x48, 0x89, 0xE5}}, {4, {0x55, 0x48, 0x8B, 0xEC}},              // push rbp; mov rbp, rsp
            {3, {0x48, 0x83, 0xEC}}, {3, {0x48, 0x81, 0xEC}},                          // sub rsp, n
            {4, {0x48, 0x89, 0x5C, 0x24}}, {4, {0x48, 0x89, 0x4C, 0x24}}, {4, {0x48, 0x89, 0x54, 0x24}}, {4, {0x48, 0x89, 0x6C, 0x24}},      // mov [rsp + n], r
            {4, {0x48, 0x89, 0x74, 0x24}}, {4, {0x4C, 0x89, 0x44, 0x24}}, {4, {0x4C, 0x89, 0x4C, 0x24}},
            {3, {0x48, 0x8B, 0xC4}},                                                   // mov rax, rsp
            {2, {0x40, 0x53}}, {2, {0x40, 0x55}}, {2, {0x40, 0x56}}, {2, {0x40, 0x57}},                                                      // push r
            {2, {0x41, 0x54}}, {2, {0x41, 0x55}}, {2, {0x41, 0x56}}, {2, {0x41, 0x57}},
        };
        for (const auto& first : kFirst)
            if (image_.inside(rva, first.length) && std::memcmp(image_.memory.data() + rva, first.bytes, first.length) == 0) return true;
        Decoded d;
        return decode(image_, rva, d) && d.is(ZYDIS_MNEMONIC_JMP) && import_of(image_, d);
    }

    bool can_be_called(uint64_t rva) const {
        if (!image_.executable(rva) || p_.is_data(rva)) return false;
        if ((p_.code.at(rva) & (CodeMap::kStart | CodeMap::kInside)) == CodeMap::kInside) return false;
        Decoded d;
        return decode(image_, rva, d);
    }

    bool reads_as_function(uint64_t rva, Origin origin) const {
        const auto after = p_.functions.upper_bound(rva);
        const uint64_t limit = std::min(after == p_.functions.end() ? kNone : after->first, next_unwind(image_, rva));
        std::unordered_set<uint64_t> seen;
        std::vector<uint64_t> open{rva};
        bool ends = false;
        Decoded d;
        while (!open.empty()) {
            uint64_t at = open.back();
            open.pop_back();
            for (; seen.insert(at).second; at = d.next()) {
                if (seen.size() > kTried) return true;
                if (at == limit) {                                                     // runs into the next function: only one that something names may do that
                    if (origin == Origin::Guess) return false;
                    ends = true;
                    break;
                }
                uint16_t two = 1;
                if (p_.is_data(at) || !decode(image_, at, d) || d.next() > limit) return false;
                if (image_.read(at, two) && two == 0) return false;                    // zeros read as add [rax], al
                if (d.info.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR || (at == rva && d.is(ZYDIS_MNEMONIC_INT3))) return false;
                const auto category = d.info.meta.category;
                const bool direct = d.operands[0].type == ZYDIS_OPERAND_TYPE_IMMEDIATE;
                const uint64_t target = direct ? target_of(d, 0) : kNone;
                if (category == ZYDIS_CATEGORY_CALL) {
                    if (direct && !can_be_called(target)) return false;
                    if (!returns(d, target)) { ends = true; break; }
                } else if (category == ZYDIS_CATEGORY_COND_BR || category == ZYDIS_CATEGORY_UNCOND_BR) {
                    if (direct && target >= rva && target < limit) open.push_back(target);
                    else if (direct && !can_be_called(target)) return false;
                    if (category == ZYDIS_CATEGORY_UNCOND_BR) { ends = true; break; }
                } else if (category == ZYDIS_CATEGORY_RET || is_trap(d)) {
                    ends = true;
                    break;
                }
            }
        }
        return ends;
    }

    static bool is_trap(const Decoded& d) {
        if (d.is(ZYDIS_MNEMONIC_INT)) return d.operands[0].imm.value.u == 0x29;
        return d.is(ZYDIS_MNEMONIC_UD2) || d.is(ZYDIS_MNEMONIC_INT3) || d.is(ZYDIS_MNEMONIC_HLT);
    }

    bool returns(const Decoded& d, uint64_t target) const {
        Step s;
        s.target = target;
        s.import = target == kNone ? import_of(image_, d) : nullptr;
        return !never_returns(p_, s);
    }

    Program& p_;
    const Image& image_;
};

}  // namespace

void guess_functions(Program& program) { Guesser(program).run(); }

}  // namespace nue::x64recomp
