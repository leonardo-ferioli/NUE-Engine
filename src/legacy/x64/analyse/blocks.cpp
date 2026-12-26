// Decodes the functions: recursive descent from each start, never a sweep (program.h). New starts found on the way (calls, jumps out of the function) are decoded too.
#include "program.h"

#include <algorithm>
#include <iterator>
#include <set>

namespace nue::x64recomp {
namespace {

class Builder {
public:
    explicit Builder(Program& program) : p_(program), image_(program.image) {}

    void run() {
        for (const auto& [rva, f] : p_.functions) queue_.insert(rva);
        while (!queue_.empty()) {
            const uint64_t rva = *queue_.begin();
            queue_.erase(queue_.begin());
            Function& f = p_.functions[rva];
            if (f.host_symbol.empty()) build(f);
        }
    }

private:
    void start(uint64_t rva) {
        if (p_.functions.count(rva)) return;
        if (!image_.executable(rva)) { p_.problem(rva, "a call or a jump goes to where there is no code"); return; }
        Function& f = p_.functions[rva];
        f.rva = rva;
        queue_.insert(rva);
        // A function whose end nobody told may have run over the new one: decode it again, now that it stops here.
        const auto it = p_.functions.find(rva);
        if (it == p_.functions.begin()) return;
        const Function& before = std::prev(it)->second;
        if (before.parts.empty() && !before.steps.empty() && before.steps.back().rva >= rva) queue_.insert(before.rva);
    }

    // Whether a jump of `f` to `rva` stays in the function.
    bool inside(const Function& f, uint64_t rva) const {
        if (rva == f.rva) return true;
        if (p_.functions.count(rva)) return false;
        for (const Extent& e : f.parts)
            if (rva >= e.begin && rva < e.end) return true;
        if (!f.parts.empty()) return false;
        const auto next = p_.functions.upper_bound(f.rva);
        const Section* s = image_.section_of(f.rva);
        const uint64_t end = std::min(next == p_.functions.end() ? kNone : next->first, s->rva + s->size);
        return rva > f.rva && rva < end;
    }

    const Import* import_of(const Decoded& d) const {
        if (d.info.operand_count_visible == 0 || d.operands[0].type != ZYDIS_OPERAND_TYPE_MEMORY) return nullptr;
        const uint64_t slot = target_of(d, 0);
        return slot == kNone ? nullptr : image_.import_at(slot);
    }

    Step classify(const Function& f, const Decoded& d) {
        Step s;
        s.rva = d.rva;
        s.length = d.info.length;
        switch (d.info.meta.category) {
        case ZYDIS_CATEGORY_CALL:
            s.target = target_of(d, 0);
            if (s.target == d.next()) break;                               // call $+5: "where am I", the emitter pushes the address
            if (d.operands[0].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) { s.target = kNone; s.flow = Flow::CallIndirect; s.import = import_of(d); }
            else { s.flow = Flow::Call; start(s.target); }
            s.returns = !never_returns(p_, s);
            break;
        case ZYDIS_CATEGORY_UNCOND_BR:
            if (d.operands[0].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) { s.flow = Flow::TailIndirect; s.import = import_of(d); break; }
            s.target = target_of(d, 0);
            s.flow = inside(f, s.target) ? Flow::Jump : Flow::TailCall;
            if (s.flow == Flow::TailCall) start(s.target);
            break;
        case ZYDIS_CATEGORY_COND_BR:                                       // jcc, jrcxz, loop
            s.target = target_of(d, 0);
            s.flow = Flow::Branch;
            if (!inside(f, s.target)) start(s.target);                     // a tail call under a condition: the emitter sees that the target is not in here
            break;
        case ZYDIS_CATEGORY_RET: s.flow = Flow::Return; break;
        default:
            switch (d.info.mnemonic) {
            case ZYDIS_MNEMONIC_UD0: case ZYDIS_MNEMONIC_UD1: case ZYDIS_MNEMONIC_UD2: case ZYDIS_MNEMONIC_INT3: case ZYDIS_MNEMONIC_HLT: s.flow = Flow::Stop; break;
            case ZYDIS_MNEMONIC_INT:                                       // int 0x29 is Windows' fail fast; int 0x2C an assertion that can go on
                if (d.operands[0].imm.value.u == 0x29) s.flow = Flow::Stop;
                break;
            default: break;
            }
        }
        return s;
    }

    // rsp set from something that is not the function's own frame.
    static bool moves_stack(const Decoded& d) {
        if (d.info.operand_count_visible == 0) return false;
        for (unsigned i = 0; i < d.info.operand_count_visible; ++i) {
            const ZydisDecodedOperand& o = d.operands[i];
            if (o.type != ZYDIS_OPERAND_TYPE_REGISTER || o.reg.value != ZYDIS_REGISTER_RSP || !(o.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
            switch (d.info.mnemonic) {
            case ZYDIS_MNEMONIC_ADD: case ZYDIS_MNEMONIC_SUB: case ZYDIS_MNEMONIC_AND: return false;
            case ZYDIS_MNEMONIC_MOV: return d.operands[1].type != ZYDIS_OPERAND_TYPE_REGISTER || d.operands[1].reg.value != ZYDIS_REGISTER_RBP;
            case ZYDIS_MNEMONIC_LEA: return d.operands[1].mem.base != ZYDIS_REGISTER_RBP && d.operands[1].mem.base != ZYDIS_REGISTER_RSP;
            default: return true;
            }
        }
        return false;
    }

    void build(Function& f) {
        std::map<uint64_t, Step> steps;
        std::set<uint64_t> labels, resume;
        std::vector<uint64_t> work{f.rva};
        f.tables.clear();
        f.moves_stack = false;
        auto enter = [&](uint64_t rva) { if (inside(f, rva) && resume.insert(rva).second) { labels.insert(rva); work.push_back(rva); } };
        if (!f.parts.empty())
            for (const ResumePoint& r : image_.resume_points) enter(r.rva);
        for (const uint64_t rva : p_.config.resume_points) enter(rva);

        for (;;) {
            while (!work.empty()) {
                uint64_t at = work.back();
                work.pop_back();
                for (uint64_t from = kNone; steps.find(at) == steps.end();) {
                    if (at != f.rva && p_.functions.count(at)) break;      // runs into another function: the emitter jumps there
                    Decoded d;
                    if (p_.is_data(at) || !decode(image_, at, d)) {
                        if (from == kNone) p_.problem(at, "a jump of %s goes to where no instruction starts", p_.symbol(f.rva).c_str());
                        else p_.problem(at, "%s runs from %llx into something that is not an instruction", p_.symbol(f.rva).c_str(), static_cast<unsigned long long>(from));
                        break;
                    }
                    const Step s = classify(f, d);
                    f.moves_stack = f.moves_stack || moves_stack(d);
                    steps.emplace(at, s);
                    if ((s.flow == Flow::Jump || s.flow == Flow::Branch) && inside(f, s.target)) { labels.insert(s.target); work.push_back(s.target); }
                    if (s.flow == Flow::CallIndirect && s.import && is_setjmp(*s.import)) enter(d.next());
                    if (!s.falls_through()) break;
                    from = at;
                    at = d.next();
                }
            }
            f.steps.clear();
            for (const auto& [rva, s] : steps) f.steps.push_back(s);
            work = find_jump_tables(p_, f);
            for (const Step& s : f.steps) steps[s.rva] = s;                // the switches it found
            for (const JumpTable& t : f.tables)
                for (const uint64_t rva : t.targets)
                    if (inside(f, rva)) labels.insert(rva); else start(rva);
            work.erase(std::remove_if(work.begin(), work.end(), [&](uint64_t rva) { return !inside(f, rva) || steps.count(rva); }), work.end());
            if (work.empty()) break;
        }

        // Where the next instruction in memory is not the one that runs next, the emitter writes a goto: that place needs a label too.
        for (size_t i = 0; i < f.steps.size(); ++i)
            if (f.steps[i].falls_through() && (i + 1 == f.steps.size() || f.steps[i + 1].rva != f.steps[i].next())) labels.insert(f.steps[i].next());
        if (!f.steps.empty() && f.steps.front().rva != f.rva) labels.insert(f.rva);
        f.labels.clear();
        for (const uint64_t rva : labels) if (f.at(rva)) f.labels.push_back(rva);
        f.resume.clear();
        for (const uint64_t rva : resume) if (f.at(rva)) f.resume.push_back(rva);
        if (f.parts.empty())                                               // a call further down named a start that this function had already run over
            for (const Step& s : f.steps) if (s.rva != f.rva && p_.functions.count(s.rva)) { queue_.insert(f.rva); break; }
    }

    bool is_setjmp(const Import& import) const {
        const auto& names = p_.config.setjmp_names;
        return std::find(names.begin(), names.end(), import.name) != names.end();
    }

    Program& p_;
    const Image& image_;
    std::set<uint64_t> queue_;
};

}  // namespace

void build_functions(Program& program) { Builder(program).run(); }

}  // namespace nue::x64recomp
