// Decodes the functions: recursive descent from each start, never a sweep (program.h). New starts found on the way (calls, jumps out of the function) are
// decoded too.
//
// A function is decoded again, from nothing, when something it was decoded with has changed: a start turned up in the middle of it, bytes it had read as code
// are a jump table, a function it calls never returns. That is cheaper than it sounds, and nothing of the wrong reading stays.
#include "program.h"

#include <algorithm>
#include <iterator>
#include <set>

namespace nue::x64recomp {
namespace {

class Builder {
public:
    explicit Builder(Program& program) : p_(program), image_(program.image) {
        if (p_.code.empty()) p_.code.reset(image_);
        setjmp_ = std::any_of(image_.imports.begin(), image_.imports.end(), [&](const Import& i) { return names_setjmp(i); });
    }

    void queue(uint64_t rva) { queue_.insert(rva); }

    // A function that is new. The ones that had run over its start have to stop there now.
    void announce(uint64_t rva) {
        queue_.insert(rva);
        const auto it = p_.functions.find(rva);
        if (it != p_.functions.begin()) {
            const Function& before = std::prev(it)->second;
            if (before.parts.empty() && !before.steps.empty() && before.steps.back().next() > rva) queue_.insert(before.rva);
        }
        if (const Function* f = owner_of(p_, rva); f && f->rva != rva) queue_.insert(f->rva);
    }

    void run() {
        while (!queue_.empty()) {
            const uint64_t rva = *queue_.begin();
            queue_.erase(queue_.begin());
            Function* f = p_.function_at(rva);
            if (f && f->host_symbol.empty()) build(*f);
        }
    }

private:
    void start(Function& from, uint64_t rva) {
        if (p_.functions.count(rva) || p_.dropped.count(rva)) return;
        if (add_function(p_, rva, Origin::Code)) announce(rva);
        else p_.problem_in(from, rva, "a call or a jump goes to where there is no code");
    }

    // Asked for every instruction, so the next start is remembered.
    bool starts_at(uint64_t rva) {
        if (rva < from_ || rva > next_ || known_ != p_.functions.size()) {
            const auto it = p_.functions.lower_bound(rva);
            from_ = rva;
            next_ = it == p_.functions.end() ? kNone : it->first;
            known_ = p_.functions.size();
        }
        return rva == next_;
    }

    void take_address(const Decoded& d) {
        uint64_t target = kNone;
        if (d.is(ZYDIS_MNEMONIC_LEA)) target = target_of(d, 1);
        else if (!image_.relocatable && d.is(ZYDIS_MNEMONIC_MOV) && d.operands[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE)
            target = d.operands[1].imm.value.u - image_.preferred_base;
        if (target != kNone && image_.executable(target)) p_.addresses_taken.push_back({d.rva, target});
    }

    Step classify(Function& f, const Decoded& d) {
        Step s;
        s.rva = d.rva;
        s.length = d.info.length;
        switch (d.info.meta.category) {
        case ZYDIS_CATEGORY_CALL:
            s.target = target_of(d, 0);
            if (s.target == d.next()) break;                               // call $+5: "where am I", the emitter pushes the address
            if (d.operands[0].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) { s.target = kNone; s.flow = Flow::CallIndirect; s.import = import_of(image_, d); }
            else { s.flow = Flow::Call; start(f, s.target); }
            s.returns = !never_returns(p_, s) && p_.last_calls.count(s.rva) == 0;
            // A compiler puts no call at the very end of a function unless it knows that nothing comes back.
            if (!f.parts.empty() && !covers(p_, f, d.next())) s.returns = false;
            break;
        case ZYDIS_CATEGORY_UNCOND_BR:
            if (d.operands[0].type != ZYDIS_OPERAND_TYPE_IMMEDIATE) { s.flow = Flow::TailIndirect; s.import = import_of(image_, d); break; }
            s.target = target_of(d, 0);
            s.flow = s.target == f.rva || (jump_stays(p_, f, s.target) && !p_.functions.count(s.target)) ? Flow::Jump : Flow::TailCall;
            if (s.flow == Flow::TailCall) start(f, s.target);
            break;
        case ZYDIS_CATEGORY_COND_BR:                                       // jcc, jrcxz, loop
            s.target = target_of(d, 0);
            s.flow = Flow::Branch;
            if (!inside(p_, f, s.target)) start(f, s.target);              // a tail call under a condition: the emitter sees that the target is not in here
            break;
        case ZYDIS_CATEGORY_RET: s.flow = Flow::Return; break;
        default:
            switch (d.info.mnemonic) {
            case ZYDIS_MNEMONIC_UD0: case ZYDIS_MNEMONIC_UD1: case ZYDIS_MNEMONIC_UD2: case ZYDIS_MNEMONIC_INT3: case ZYDIS_MNEMONIC_HLT:
                s.flow = Flow::Stop;
                break;
            case ZYDIS_MNEMONIC_INT:                                       // int 0x29 is Windows' fail fast; int 0x2C an assertion that can go on
                if (d.operands[0].imm.value.u == 0x29) s.flow = Flow::Stop;
                break;
            case ZYDIS_MNEMONIC_LEA: case ZYDIS_MNEMONIC_MOV: take_address(d); break;
            default: break;
            }
        }
        return s;
    }

    // rsp set from something that is not the function's own frame.
    static bool moves_stack(const Decoded& d) {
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

    bool names_setjmp(const Import& import) const {
        const auto& more = p_.config.setjmp_names;
        for (const char* name : {"setjmp", "_setjmp", "sigsetjmp", "__sigsetjmp", "_setjmpex", "__intrinsic_setjmp", "__intrinsic_setjmpex"})
            if (import.name == name) return true;
        return std::find(more.begin(), more.end(), import.name) != more.end();
    }

    // The import whose address was put in a register a few instructions before the call of that register, which is the last step: so does a compiler that does
    // not optimise, and one that calls the same import several times. Only for what a wrong answer does not hurt: one place more to enter at.
    const Import* loaded_import() const {
        if (code_.operands[0].type != ZYDIS_OPERAND_TYPE_REGISTER) return nullptr;
        const ZydisRegister called = code_.operands[0].reg.value;
        Decoded d;
        for (size_t i = steps_.size() - 1, left = 32; i > 0 && left > 0; --i, --left) {
            const Step& s = steps_[i - 1];
            if (s.next() != steps_[i].rva || !s.falls_through() || !decode(image_, s.rva, d)) return nullptr;
            for (unsigned o = 0; o < d.info.operand_count; ++o) {
                const ZydisDecodedOperand& to = d.operands[o];
                if (to.type != ZYDIS_OPERAND_TYPE_REGISTER || !(to.actions & ZYDIS_OPERAND_ACTION_MASK_WRITE)) continue;
                if (ZydisRegisterGetLargestEnclosing(ZYDIS_MACHINE_MODE_LONG_64, to.reg.value) == called)
                    return d.is(ZYDIS_MNEMONIC_MOV) ? import_of(image_, d, 1) : nullptr;
            }
        }
        return nullptr;
    }

    // setjmp returns once more, through longjmp: the place behind the call is one the function can be entered at.
    bool is_setjmp(const Step& call) const {
        if (!setjmp_) return false;
        const Import* import = call.import;
        if (call.flow == Flow::Call) {
            if (const Function* f = p_.function_at(call.target)) import = f->thunk;
        } else if (!import) {
            import = loaded_import();
        }
        return import && names_setjmp(*import);
    }

    void enter(const Function& f, uint64_t rva) { if (inside(p_, f, rva) && resume_.insert(rva).second) work_.push_back(rva); }

    // The resume points that lie in the function. An address in the middle of a function that was entered there from elsewhere belongs to that function, not
    // to the piece.
    void enter_listed(const Function& f) {
        const auto& points = p_.resume_points;
        if (points.empty()) return;
        const auto between = [&](uint64_t begin, uint64_t end) {
            for (auto it = std::lower_bound(points.begin(), points.end(), begin); it != points.end() && *it < end; ++it) enter(f, *it);
        };
        for (const Extent& e : f.parts) between(e.begin, e.end);
        if (!f.parts.empty() || (!image_.unwind.empty() && unwind_at(image_, f.rva))) return;
        const auto next = p_.functions.upper_bound(f.rva);
        between(f.rva, next == p_.functions.end() ? kNone : next->first);
    }

    // Nothing is decoded at `rva`. `ran`: the instruction before it goes on to here; else a jump does.
    void not_code(Function& f, uint64_t rva, bool ran) {
        if (ran) {
            Step& s = steps_.back();
            // What follows a call and is no code says that the call does not come back; that a compiler knew it, and we did not, is no mistake of anybody.
            if (s.flow == Flow::Call || s.flow == Flow::CallIndirect) { s.returns = false; return; }
            p_.problem_in(f, rva, "%s runs from %llx into something that is not an instruction", p_.symbol(f.rva).c_str(),
                          static_cast<unsigned long long>(s.rva));
        } else {
            p_.problem_in(f, rva, "a jump of %s goes to where no instruction starts", p_.symbol(f.rva).c_str());
        }
        f.unreadable = true;
    }

    void descend(Function& f) {
        while (!work_.empty()) {
            uint64_t at = work_.back();
            work_.pop_back();
            for (bool ran = false; !(p_.code.at(at) & CodeMap::kSeen); ran = true) {
                if (at != f.rva && starts_at(at)) break;                   // runs into another function: the emitter jumps there
                if (p_.is_data(at) || !decode(image_, at, code_) || p_.is_data(code_.next() - 1)) { not_code(f, at, ran); break; }
                const Step s = classify(f, code_);
                f.moves_stack = f.moves_stack || moves_stack(code_);
                switches_ = switches_ || (s.flow == Flow::TailIndirect && !s.import);
                p_.code.set(at, CodeMap::kSeen);
                steps_.push_back(s);
                if ((s.flow == Flow::Jump || s.flow == Flow::Branch) && inside(p_, f, s.target)) work_.push_back(s.target);
                if ((s.flow == Flow::Call || s.flow == Flow::CallIndirect) && is_setjmp(s)) enter(f, s.next());
                if (!s.falls_through()) break;
                at = s.next();
            }
        }
        std::sort(steps_.begin(), steps_.end(), [](const Step& a, const Step& b) { return a.rva < b.rva; });
    }

    // Another function had read the bytes of a table as code: it ran over the end of what it has.
    void take_back(const Function& f) {
        for (const JumpTable& t : f.tables)
            for (const uint64_t begin : {t.table, t.index_table}) {
                const auto& data = p_.data_in_code;
                const auto it = std::lower_bound(data.begin(), data.end(), begin, [](const Extent& e, uint64_t v) { return e.begin < v; });
                if (it == data.end() || it->begin != begin) continue;
                for (uint64_t at = begin; at < it->end; ++at) {
                    if (!(p_.code.at(at) & (CodeMap::kStart | CodeMap::kInside))) continue;
                    if (const Function* other = owner_of(p_, at, &f)) queue_.insert(other->rva);
                    break;
                }
            }
    }

    void forget_seen() { for (const Step& s : steps_) p_.code.clear(s.rva, CodeMap::kSeen); }

    // False: a table was found where code had been read. What was read wrong is gone, and the table's bytes are known now.
    bool decode_all(Function& f) {
        steps_.clear();
        resume_.clear();
        f.tables.clear();
        f.problems.clear();
        f.unreadable = f.moves_stack = switches_ = false;
        work_.assign(1, f.rva);
        enter_listed(f);
        for (;;) {
            descend(f);
            if (!switches_) break;
            f.steps.swap(steps_);                                          // find_jump_tables reads and marks the steps of the function
            const std::vector<uint64_t> targets = find_jump_tables(p_, f);
            f.steps.swap(steps_);
            const auto is_data = [&](const Step& s) { return p_.is_data(s.rva) || p_.is_data(s.next() - 1); };
            const bool was_code = !targets.empty() && std::any_of(steps_.begin(), steps_.end(), is_data);
            take_back(f);
            if (was_code) { forget_seen(); return false; }
            for (const uint64_t rva : targets) if (inside(p_, f, rva)) work_.push_back(rva); else start(f, rva);
            if (work_.empty()) break;
        }
        forget_seen();
        return true;
    }

    void build(Function& f) {
        for (const Step& s : f.steps) p_.code.remove(s.rva, s.length);
        f.steps.clear();
        while (!decode_all(f)) {}                                          // every time with one more table known
        f.built = true;
        f.steps.assign(steps_.begin(), steps_.end());
        for (const Step& s : f.steps) p_.code.add(s.rva, s.length);

        std::vector<uint64_t>& labels = f.labels;
        labels.clear();
        const auto label = [&](uint64_t rva) { if (!f.at(rva)) return false; labels.push_back(rva); return true; };
        for (size_t i = 0; i < f.steps.size(); ++i) {
            Step& s = f.steps[i];
            if (s.flow == Flow::Jump && !label(s.target)) s.flow = Flow::TailCall;
            if (s.flow == Flow::Branch) s.leaves = !label(s.target);
            // Where the next instruction in memory is not the one that runs next, the emitter writes a goto: that place needs a label too.
            if (s.falls_through() && (i + 1 == f.steps.size() || f.steps[i + 1].rva != s.next())) label(s.next());
        }
        for (const JumpTable& t : f.tables) for (const uint64_t rva : t.targets) label(rva);
        if (!f.steps.empty() && f.steps.front().rva != f.rva) label(f.rva);
        f.resume.clear();
        for (const uint64_t rva : resume_) if (label(rva)) f.resume.push_back(rva);
        std::sort(labels.begin(), labels.end());
        labels.erase(std::unique(labels.begin(), labels.end()), labels.end());
        if (switches_) report_unknown_switches(p_, f);
        if (cut(f)) queue_.insert(f.rva);
    }

    // Whether a call further down named a start that this function had already run over.
    bool cut(const Function& f) const {
        const auto between = [&](uint64_t begin, uint64_t end) {
            for (auto it = p_.functions.lower_bound(begin); it != p_.functions.end() && it->first < end; ++it)
                if (it->first != f.rva && f.at(it->first)) return true;
            return false;
        };
        if (f.parts.empty()) return !f.steps.empty() && between(f.steps.front().rva, f.steps.back().next());
        for (const Extent& e : f.parts) if (between(e.begin, e.end)) return true;
        return false;
    }

    Program& p_;
    const Image& image_;
    bool setjmp_ = false;                                                  // the image has an import that returns twice
    std::set<uint64_t> queue_;
    // of the function being decoded
    std::vector<Step> steps_;
    std::vector<uint64_t> work_;
    std::set<uint64_t> resume_;
    bool switches_ = false;                  // it has indirect jumps that can be a switch
    Decoded code_;
    // starts_at
    uint64_t from_ = 1, next_ = 0;
    size_t known_ = 0;
};

}  // namespace

void build_functions(Program& program) {
    Builder builder(program);
    for (const auto& [rva, f] : program.functions) if (!f.built) builder.queue(rva);
    builder.run();
}

void rebuild_functions(Program& program, const std::vector<uint64_t>& which) {
    Builder builder(program);
    for (const uint64_t rva : which) {
        const Function* f = program.function_at(rva);
        if (!f) continue;
        if (f->built) builder.queue(rva); else builder.announce(rva);
    }
    builder.run();
}

}  // namespace nue::x64recomp
