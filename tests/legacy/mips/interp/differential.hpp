// Every function of the guests of tests/legacy/mips both ways: interpreted, and as nue_mips_recomp translated it. The same registers and the same memory go in, made at random, and the whole context, the memory, what the
// host was asked and the guest time must come out the same.
//
// A function that gets random registers may load from anywhere, jump anywhere, or never end. It is interpreted first, in a memory with windows (windows.hpp); when it leaves them, jumps out of the program or takes too
// long, that trial is not counted and another one is made. Registers and memory hold numbers, small and large, and also pointers into the window for data, addresses of functions, and the return address, so that
// functions that need such things find them often enough.
#pragma once

#include "mips/pipeline_machine.hpp"
#include "nue_legacy/mips/ops/vfpu_control.hpp"
#include "nue_test.h"
#include "run.hpp"
#include "windows.hpp"

#include <map>
#include <set>

namespace nue::legacy::mips::test {

template <class Env> struct Guest {
    const char* name;
    std::string file;                                                    // the program, <name>.nmp
    const CodeModule<typename Env::Context>& module;
    bool counts;                                                         // made with checkpoints: the time must be the same
    std::set<std::string> left_out = {};                                 // functions that never end
    std::set<std::string> different = {};                                // functions whose translation is meant to be something else: these must not come out the same, or the comparison sees nothing
    std::set<std::string> not_called = {};                               // functions that no other one gets as a pointer: they come back elsewhere, and code without checked returns does not look
    bool nearest = false;                                                // starts in the usual rounding mode: in another one, the vector unit's translation is different where a function does not set it (ops_vfpu.md)
    Profile profile = Profile::none;                                     // for the interpreter: the I/O processor says so
    unsigned unfinished = 0;                                             // how many functions may go astray whatever they get: made at random, some do
};

class Numbers {
public:
    uint32_t next() { state_ += 0x9E3779B97F4A7C15ull; return uint32_t(mixed(state_) >> 32); }
    uint32_t below(uint32_t n) { return next() % n; }
    uint32_t word() {
        static constexpr uint32_t edges[] = {0, 1, 2, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0x3F800000, 0xBF800000, 0x40000000, 0x7F800000, 0xFF800000, 0x7F800001, 0x7FC00000, 0x7F7FFFFF, 0x00800000, 0x00000001, 0x807FFFFF, 0x4F000000,
                                             0xCF000000, 0x3F000000, 0x8000, 0xFFFF8000, 0x00FF00FF, 0x41200000};
        switch (below(5)) {
        case 0: return edges[below(uint32_t(sizeof edges / sizeof *edges))];
        case 1: return below(4) ? below(100) : 0u - (1 + below(15));          // not kHostReturn: whoever jumps there has come home
        case 2: return (next() & 0x80000000) | (110 + below(40)) << 23 | (next() & 0x7FFFFF);       // numbers of ordinary size for floating point
        default: return next();
        }
    }
private:
    uint64_t state_ = 20260727;
};

template <class Env> class Differential {
public:
    using Context = typename Env::Context;
    using Memory = typename Env::Memory;
    using Watched = Checked<Memory>;
    static constexpr uint32_t kBytes = 1u << 20, kSteps = 6000, kStack = 0x000EF800;
    static constexpr Window kData{0x000E0000, 0x000E2000}, kStackWindow{0x000EE000, 0x000F0000}, kFirstBytes{0, 0x100}, kUnit{0x000C4000, 0x000C5000};       // the last one is vector unit 0's data memory

    explicit Differential(const Guest<Env>& guest) : guest_(guest), table_(Memory::code_mask), imports_(Memory::code_mask), interpreter_(nullptr, options()), one_(kBytes + 64), other_(kBytes + 64), start_(kBytes + 64) {
        std::string error;
        if (!Program::load_file(guest.file, &program_, &error)) { std::printf("cannot read the guest: %s\n", error.c_str()); std::exit(1); }
        for (uint32_t k = 0; k < guest.module.import_count; ++k) {
            guest.module.import_slots[k] = &imported;
            imports_.set(guest.module.imports[k].address, &imported);
        }
        windows_ = {kFirstBytes, kData, kStackWindow, kUnit};                                    // filled at random; what comes behind them is the guest's own data
        for (const ProgramSection& s : program_.sections) if (!s.code) windows_.push_back({Memory::fold(s.address), Memory::fold(s.address) + ((s.size + 15) & ~15u)});
        Watched::windows = windows_;
        segment_ = guest.module.sections[0].address & ~Memory::fold(0xFFFFFFFFu);
        checked_ = guest.module.sections[0].resumable;
        host_one_.memory = one_.data();
        host_other_.memory = other_.data();
        host_other_.table = &table_;
        host_one_.back = host_other_.back = kHostReturn;
        for (const ProgramSymbol& s : program_.symbols) names_[{s.section, s.offset}] = s.name;
    }

    // All of the guest: the sections that are always there, and with them each of those that share an address
    void run() {
        std::printf("%s:", guest_.name);
        std::vector<uint32_t> resident, overlays;
        for (uint32_t k = 0; k < guest_.module.section_count; ++k) (guest_.module.sections[k].key ? overlays : resident).push_back(k);
        for (const uint32_t k : resident) load(k);
        for (const uint32_t k : overlays) { load(k); functions_of(k); }
        for (const uint32_t k : resident) functions_of(k);
        std::printf("\n  %u functions, %u trials, %u of them with the host, %u wrong, %u functions without a trial\n", functions_, trials_, with_host_, wrong_, unfinished_);
        CHECK(functions_ > 0);
        CHECK(unfinished_ <= guest_.unfinished);
        CHECK_EQ(wrong_, 0u);
    }

private:
    InterpreterOptions options() const {
        InterpreterOptions o;
        o.profile = guest_.profile;
        return o;
    }
    static void imported(Context& ctx, uint8_t*) {
        set32(ctx.r[2], lo32(ctx.r[4]) * 31 + lo32(ctx.r[5]));
        ctx.pc = lo32(ctx.r[31]);
    }

    void load(uint32_t index) {
        const CodeSection<Context>& section = guest_.module.sections[index];
        const ProgramSection& from = bytes_of(index);
        const uint32_t at = Memory::fold(section.address);
        for (std::vector<uint8_t>* m : {&one_, &other_, &start_}) std::memcpy(m->data() + at, from.bytes.data(), from.bytes.size());
        table_.add(section, section.address);
        table_.add_imports(guest_.module);
        if (!from.code) return;
        const Window window{at, at + ((section.size + 15) & ~15u)};
        std::erase_if(host_one_.code, [&](const Window& w) { return w.begin < window.end && window.begin < w.end; });
        host_one_.code.push_back(window);
    }
    const ProgramSection& bytes_of(uint32_t index) const {
        for (const ProgramSection& s : program_.sections) if (s.name == guest_.module.sections[index].name) return s;
        std::printf("the guest has no section %s\n", guest_.module.sections[index].name);
        std::exit(1);
    }
    std::string name_of(uint32_t index, const CodeEntry<Context>& e) const {
        const auto found = names_.find({uint32_t(&bytes_of(index) - program_.sections.data()), e.offset});
        return found == names_.end() ? "function at " + digits(&e.offset, 4) : found->second;
    }

    void functions_of(uint32_t index) {
        const CodeSection<Context>& section = guest_.module.sections[index];
        pointers_.clear();
        for (uint32_t k = 0; k < section.entry_count; ++k) if (!guest_.not_called.count(name_of(index, section.entries[k]))) pointers_.push_back(section.address + section.entries[k].offset);
        for (uint32_t k = 0; k < section.entry_count; ++k) {
            const std::string name = name_of(index, section.entries[k]);
            if (guest_.left_out.count(name) || imports_.find(section.address + section.entries[k].offset)) continue;
            ++functions_;
            std::printf(functions_ % 12 == 1 ? "\n  %s" : " %s", name.c_str());                 // when a translation never ends, this says which
            function(name, section.address + section.entries[k].offset);
        }
    }

    void function(const std::string& name, uint32_t address) {
        constexpr unsigned kWanted = 48, kAttempts = 4000;
        const bool other = guest_.different.count(name) != 0;
        unsigned done = 0, differ = 0;
        for (unsigned attempt = 0; attempt < kAttempts && done < kWanted; ++attempt) {
            Context first{}, second{};
            prepare(first);
            first.pc = address;
            second = first;
            Slice time_one{kTime, uint64_t(kTime)}, time_other = time_one;
            first.host = &host_one_;
            second.host = &host_other_;
            first.slice = &time_one;
            second.slice = &time_other;
            table_.attach(second);
            table_.attach(first);
            fill();
            host_one_.clear();
            host_other_.clear();
            enter_guest(first);
            const bool ended = interpret(first);
            leave_guest(first);
            if (!ended) continue;
            enter_guest(second);
            table_.run(second, other_.data(), kHostReturn);
            leave_guest(second);
            ++done;
            ++trials_;
            if (!host_one_.events.empty()) ++with_host_;
            const std::string text = compare(first, second, time_one, time_other);
            if (text.empty()) continue;
            ++differ;
            if (!other && ++wrong_ <= 40) std::printf("\n  %s, interpreted / translated: %s\n", name.c_str(), text.c_str());
        }
        if (other && !differ && ++wrong_) std::printf("\n  %s: should be different, and is not\n", name.c_str());
        if (!done) {
            std::printf("\n  %s: no trial came to its end%s%s\n", name.c_str(), host_one_.unknown.empty() ? "" : ": ", host_one_.unknown.c_str());
            ++unfinished_;
        }
    }

    bool interpret(Context& ctx) {
        interp::Pending pending;
        bool call = false;                                               // the last jump was one through a register that leaves a way back: that is no return, wherever it goes
        for (unsigned step = 0; step < kSteps; ++step) {
            if (!pending.slot) {
                if (ctx.pc == kHostReturn) { interpreter_.settle(ctx, pending); return !call; }
                if (Function<Context>* f = imports_.find(ctx.pc)) { interpreter_.settle(ctx, pending); f(ctx, one_.data()); continue; }
                bool code = (ctx.pc & 3) == 0 && !Memory::is_device(ctx.pc);
                if (code) {
                    code = false;
                    for (const Window& w : host_one_.code) code = code || w.has(Memory::fold(ctx.pc));
                }
                if (!code) return false;
                call = (load_memory<Memory, uint32_t>(one_.data(), ctx.pc) & 0xFC00003Fu) == 0x09;                  // jalr; its slot comes next
            }
            interpreter_.step(ctx, one_.data(), pending);
            if (host_one_.strayed) return false;
        }
        return false;
    }

    // What is not the same; "" when everything is
    std::string compare(const Context& first, const Context& second, const Slice& time_one, const Slice& time_other) {
        std::string text = differences(first, second);
        if (host_other_.lost) text += "; the translation got lost";
        if (guest_.counts && time_one.left != time_other.left) text += "; time " + std::to_string(kTime - time_one.left) + " / " + std::to_string(kTime - time_other.left);
        for (const Window& w : windows_) for (uint32_t at = w.begin; at < w.end; at += 4) if (std::memcmp(one_.data() + at, other_.data() + at, 4)) {
            text += "; memory " + digits(&at, 4) + ": " + digits(one_.data() + at, 4) + " / " + digits(other_.data() + at, 4);
            break;
        }
        const auto &x = host_one_.events, &y = host_other_.events;
        for (size_t k = 0; k < x.size() || k < y.size(); ++k) {
            if (k < x.size() && k < y.size() && x[k] == y[k]) continue;
            text += "; what the host was asked, " + std::to_string(k) + ": " + (k < x.size() ? line(x[k]) : "nothing") + " / " + (k < y.size() ? line(y[k]) : "nothing");
            break;
        }
        return text;
    }
    static std::string line(const typename Recorder<Context, Memory>::Event& e) {
        return std::string(e.what) + " " + digits(&e.at, 4) + " " + digits(&e.next, 4) + " " + digits(&e.value, 8) + " (registers " + digits(&e.registers, 8) + ")";
    }

    // ---- registers and memory
    uint32_t pointer() { return segment_ | (kData.begin + 0x100 + (random_.below(0x1800) & ~15u)); }
    uint32_t value() {
        if (checked_ && random_.below(16) == 0) return kHostReturn;      // programs that keep the way back in another register. Without checked returns only ra goes back
        switch (random_.below(10)) {
        case 0: case 1: case 2: case 3: return pointer();
        case 4: return pointer() + random_.below(16);
        case 5: case 6: return random_.below(40);
        case 7: return pointers_.empty() ? 0 : pointers_[random_.below(uint32_t(pointers_.size()))];
        default: return random_.word();
        }
    }
    void prepare(Context& ctx) {
        for (unsigned n = 1; n < 32; ++n) {
            set32(ctx.r[n], value());
            if constexpr (sizeof(typename Context::Gpr) >= 8) if (random_.below(8) == 0) set64(ctx.r[n], uint64_t(random_.word()) << 32 | random_.word());
            if constexpr (sizeof(typename Context::Gpr) == 16) ctx.r[n].u64[1] = uint64_t(random_.word()) << 32 | random_.word();
        }
        set32(ctx.r[29], segment_ | kStack);
        set32(ctx.r[31], kHostReturn);
        set32(ctx.hi, random_.word());
        set32(ctx.lo, random_.word());
        own_registers(ctx);
    }
    void own_registers(R3000Context& ctx) { for (unsigned n = 0; n < 32; ++n) { ctx.cop2_data[n] = random_.word(); ctx.cop2_control[n] = random_.word(); } }
    void own_registers(Vr4300Context& ctx) {
        for (Fpr64& f : ctx.f) f.u64 = uint64_t(random_.word()) << 32 | random_.word();
        ctx.fcr31 = random_.next() & 0x0183FFFF;
        ctx.fr = uint8_t(random_.below(2));
        ctx.cop0_status = uint32_t(ctx.fr) << 26;
        ctx.ll_bit = uint8_t(random_.below(2));
    }
    void own_registers(R5900Context& ctx) {
        ctx.hi.u64[1] = uint64_t(int64_t(int32_t(random_.word())));
        ctx.lo.u64[1] = uint64_t(int64_t(int32_t(random_.word())));
        for (Fpr32& f : ctx.f) f.u32 = random_.word();
        ctx.acc.u32 = random_.word();
        ctx.acc_over = uint8_t(random_.below(2));
        ctx.fcr31 = random_.next() & 0x0083C078;
        ctx.sa = random_.below(16);
        for (unsigned n = 0; n < 32; ++n) for (unsigned lane = 0; lane < 4; ++lane) ctx.vf[n].u32[lane] = n ? random_.word() : lane == 3 ? 0x3F800000 : 0;
        for (uint32_t& lane : ctx.vacc.u32) lane = random_.word();
        ctx.vacc_over = uint8_t(random_.below(16));
        for (unsigned n = 1; n < 16; ++n) ctx.vi[n] = uint16_t(random_.below(4) ? random_.below(0x100) : random_.next());
        ctx.vu_status = random_.next() & 0xFFF;
        ctx.vu_mac = random_.next() & 0xFFFF;
        ctx.vu_clip = random_.next() & 0xFFFFFF;
        ctx.vu_r = 0x3F800000 | (random_.next() & 0x7FFFFF);
        ctx.vu_i.u32 = random_.word();
        ctx.vu_q.u32 = random_.word();
        ctx.vu_cmsar0 = random_.next() & 0xFFFF;
        ctx.vu_tpc = random_.next() & 0xFFFF;
    }
    void own_registers(AllegrexContext& ctx) {
        for (Fpr32& f : ctx.f) f.u32 = random_.word();
        ctx.fcr31 = random_.next() & (guest_.nearest ? 0x0181FFFC : 0x0181FFFF);
        ctx.ll_bit = random_.below(2);
        for (float& v : ctx.v) v = ops::vfpu::number(random_.word());
        ops::vfpu::reset_control(ctx);
        for (unsigned n = 0; n < 16; ++n) if (n < 3 ? random_.below(2) != 0 : n == 3 || n == 4 || n >= 8) ops::vfpu::write_control(ctx, n, random_.next());
    }
    // Numbers at random, and pointers among them. The guest's own sections begin every trial as they are in the program: a jump table of random addresses would test nothing.
    void fill() {
        for (size_t k = 0; k < windows_.size(); ++k) {
            const Window& w = windows_[k];
            if (k < kRandomWindows) for (uint32_t at = w.begin; at < w.end; at += 4) {
                const uint32_t kind = random_.below(32), v = kind < 4 ? kHostReturn : kind < 7 ? value() : random_.word();
                store_memory<Memory, uint32_t>(start_.data(), at, v);                               // all memories here see an offset below 1 MiB at its own address
            }
            std::memcpy(one_.data() + w.begin, start_.data() + w.begin, w.end - w.begin);
            std::memcpy(other_.data() + w.begin, start_.data() + w.begin, w.end - w.begin);
        }
    }

    static constexpr int64_t kTime = 10000000;                           // cycles, more than any trial takes
    static constexpr size_t kRandomWindows = 4;
    const Guest<Env>& guest_;
    Program program_;
    FunctionTable<Context> table_, imports_;
    Interpreter<Context, Watched> interpreter_;
    std::vector<uint8_t> one_, other_, start_;                           // of the interpreter, of the translation, and what both begin with
    Recorder<Context, Memory> host_one_, host_other_;
    std::vector<Window> windows_;
    std::vector<uint32_t> pointers_;
    std::map<std::pair<uint32_t, uint32_t>, std::string> names_;
    Numbers random_;
    uint32_t segment_ = 0;
    bool checked_ = false;                                               // made with checked returns
    unsigned functions_ = 0, trials_ = 0, with_host_ = 0, wrong_ = 0, unfinished_ = 0;
};

template <class Env> void compare_both_ways(const Guest<Env>& guest) { Differential<Env>(guest).run(); }

}  // namespace nue::legacy::mips::test
