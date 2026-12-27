// Runs the recompiled cases of a suite and compares them with the processor's answers:
//
//   <test> <suite> <folder> [<oracle>]
//
// The answers are <suite>.expected. With an oracle they are recorded first, on this machine. NUE_X86_EXPECTED names a folder with those of another machine: that is how
// arm64, which has no x86 to ask, is compared with one. With neither the test runs every case, so that none faults, and says that it was skipped.
#include "compare.hpp"

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/x86/module.h"
#include "nue_legacy/x86/x87.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <vector>

extern const nue::legacy::x86::X86Module whole_module, live_module;

namespace {
using namespace insn;
using namespace nue::legacy::x86;

struct Over {};                                                         // the case ended with a fault

class Recorder : public Machine {
public:
    uint32_t vector = kNoFault;
    std::string unexpected;

    void raise(X86Context&, uint32_t, uint32_t status) override {
        vector = status == kStatusIntegerDivideByZero || status == kStatusIntegerOverflow ? 0 : status >= 0xC000008D && status <= 0xC0000093 ? 16 : status;
        throw Over{};
    }
    void interrupt(X86Context&, uint32_t, uint32_t n) override { vector = n; throw Over{}; }
    [[noreturn]] void trap(X86Context&, uint32_t, const char* why) override {
        if (std::strcmp(why, "ud2") != 0) unexpected = why;
        vector = 6;
        throw Over{};
    }
    void privileged(X86Context&, uint32_t, const char* text) override { unexpected = text; }
    uint32_t read(X86Context&, uint32_t address, uint32_t) override { return outside(address); }
    void write(X86Context&, uint32_t address, uint32_t, uint32_t) override { outside(address); }
    void unknown_call(X86Context& ctx, uint32_t target) override { unexpected = "a call of an unknown address"; vector = target; ctx.esp.u32 += 4; throw Over{}; }

private:
    uint32_t outside(uint32_t address) { unexpected = "an address outside of memory"; vector = address; throw Over{}; }
};

std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Files {
    std::vector<uint8_t> file, answers;
    const Header* header = nullptr;
    const Case* cases = nullptr;

    bool open(const std::string& path) {
        file = read_file(path);
        header = reinterpret_cast<const Header*>(file.data());
        if (file.size() < sizeof(Header) || header->magic != kVectorsMagic || header->version != kVersion) return false;
        cases = reinterpret_cast<const Case*>(header + 1);
        return true;
    }
    bool open_answers(const std::string& path) {
        answers = read_file(path);
        const Answers* const a = reinterpret_cast<const Answers*>(answers.data());
        if (answers.size() < sizeof(Answers) || a->magic != kAnswersMagic || a->version != kVersion) { std::printf("no answers in %s\n", path.c_str()); return false; }
        if (a->vectors != hash(file.data(), uint32_t(file.size()))) { std::printf("%s answers other cases\n", path.c_str()); return false; }
        return true;
    }
};

class Runner {
public:
    long long runs = 0, skipped = 0, elsewhere = 0, almost = 0, faults = 0;
    int wrong = 0;                                                      // cases
    std::map<std::string, int> wrong_by_name;

    Runner() : memory_(nue::legacy::ArenaMemory::create()), pristine_(kWindowBytes), before_(kWindowBytes), wanted_(kWindowBytes) { fill_window(pristine_.data()); }
    bool ready() const { return memory_ && NUE_SUCCEEDED(memory_->commit(kWindow, kWindowBytes, nue::legacy::kPageReadWrite)); }

    // `answers`: null to run without a comparison.
    bool run(const Files& suite, const X86Module& module, const uint32_t* answers, const uint32_t* end) {
        FunctionTable functions;
        x86_add_module(functions, module);
        x86_init(ctx_, memory_->base(), functions, machine_);
        for (uint32_t n = 0; n < suite.header->cases; ++n) {
            const Case& c = suite.cases[n];
            const FunctionTable::Entry* const function = functions.find(c.address);
            if (!function) { std::printf("no function for %s\n", c.text); return false; }
            int reported = 0;
            for (uint32_t k = 0; k < c.runs; ++k) {
                std::memcpy(before_.data(), pristine_.data(), kWindowBytes);
                State in;
                make_input(c, k, in, before_.data());
                const State got = execute(c, in, function->function);
                if (!machine_.unexpected.empty()) { std::printf("  %s: %s\n", c.text, machine_.unexpected.c_str()); ++wrong; machine_.unexpected.clear(); }
                if (!answers) { ++runs; continue; }
                if (answers >= end) { std::printf("the answers end in %s\n", c.text); return false; }
                State want = in;
                if (!read_answer(answers, end, want)) { std::printf("the answers of %s are broken\n", c.text); return false; }
                if (want.vector == kNotRun) { ++elsewhere; continue; }
                compare_with(c, k, in, want, got, reported);
            }
            wrong += reported != 0;
            if (reported) ++wrong_by_name[name_of(c)];
        }
        return !answers || answers == end;
    }
    static std::string name_of(const Case& c) {
        const std::string s = c.text;
        return s.substr(0, s.find_first_of(" ;"));
    }

private:
    std::unique_ptr<nue::legacy::ArenaMemory> memory_;
    std::vector<uint8_t> pristine_, before_, wanted_;
    X86Context ctx_;
    Recorder machine_;
    bool memory_known_ = true;
    int printed_ = 0;

    uint8_t* window() const { return memory_->base() + kWindow; }

    State execute(const Case& c, const State& in, X86Function* function) {
        std::memcpy(window(), before_.data(), kWindowBytes);
        for (int n = 0; n < 8; ++n) ctx_.r[n].slot = in.r[n];
        ctx_.eflags = in.eflags;
        ctx_.fs_base = kFs;
        x87_fxrstor(ctx_, in.fx);                                       // MXCSR becomes the host's
        // An mm register keeps its value under tags that say empty, as emms leaves them. The image alone does not say that these are mm values.
        const uint32_t top = uint32_t(insn::get(in.fx + kFxStatus, 2)) >> 11 & 7;
        if (c.unit == Unit::Mmx || c.unit == Unit::Mixed) for (uint32_t n = 0; n < 8; ++n) ctx_.st[(top + n) & 7].mm = insn::get(in.fx + kFxRegisters + 16 * n, 8);
        machine_.vector = kNoFault;
        try {
            function(ctx_, memory_->base());
        } catch (const Over&) {
            ++faults;
        }
        State out = in;
        for (int n = 0; n < 8; ++n) out.r[n] = ctx_.r[n].u32;
        out.eflags = ctx_.eflags;
        out.vector = machine_.vector;
        x87_fxsave(ctx_, out.fx);
        x86_host_float(0x1F80);
        return out;
    }
    // What changed, put over the state and the window that went in.
    bool read_answer(const uint32_t*& at, const uint32_t* end, State& want) {
        const uint32_t head = *at++, registers = head & 0xFFFF;
        memory_known_ = head >> 16 != kMemoryUnknown;
        const uint32_t memory = memory_known_ ? head >> 16 : 0;
        if (uint64_t(end - at) < 2 * uint64_t(registers + memory)) return false;
        for (uint32_t n = 0; n < registers; ++n, at += 2) { if (at[0] >= sizeof(State) / 4) return false; std::memcpy(reinterpret_cast<uint8_t*>(&want) + 4 * at[0], at + 1, 4); }
        std::memcpy(wanted_.data(), memory_known_ ? before_.data() : window(), kWindowBytes);
        for (uint32_t n = 0; n < memory; ++n, at += 2) { if (at[0] >= kWindowBytes / 4) return false; std::memcpy(wanted_.data() + 4 * at[0], at + 1, 4); }
        return true;
    }
    void compare_with(const Case& c, uint32_t k, const State& in, const State& want, const State& got, int& reported) {
        std::string why;
        const Verdict v = compare(c, in, before_.data(), {want, wanted_.data()}, {got, window()}, why, almost);
        if (v == Verdict::Skipped) { ++skipped; return; }
        ++runs;
        if (v == Verdict::Same) return;
        if (++reported > 2 || ++printed_ > 80) return;
        std::printf("  %s (%08x, run %u): %s\n      %s\n", c.text, unsigned(c.address), unsigned(k), why.c_str(), input_text(c, in).c_str());
    }
};

bool record(const std::string& oracle, const std::string& vectors, const std::string& answers) {
    std::string command = "\"" + oracle + "\" \"" + vectors + "\" \"" + answers + "\"";
#ifdef _WIN32
    command = "\"" + command + "\"";                                    // cmd takes the outer quotes away
#endif
    std::fflush(stdout);
    const int code = std::system(command.c_str());
    if (code) std::printf("the oracle ended with %d\n", code);
    return code == 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) { std::printf("<suite> <folder> [<oracle>]\n"); return 2; }
    const std::string name = argv[1], folder = argv[2], vectors = folder + "/" + name + ".vec";
    Files suite;
    if (!suite.open(vectors)) { std::printf("no vectors in %s\n", vectors.c_str()); return 1; }
    std::string answers = folder + "/" + name + ".expected";
    const char* const elsewhere = std::getenv("NUE_X86_EXPECTED");
    bool have = false;
    if (elsewhere && *elsewhere) { answers = std::string(elsewhere) + "/" + name + ".expected"; have = true; }
    else if (argc > 3) { if (!record(argv[3], vectors, answers)) return 1; have = true; }
    if (have && !suite.open_answers(answers)) return 1;

    std::set<std::string> names;
    for (uint32_t n = 0; n < suite.header->cases; ++n) names.insert(Runner::name_of(suite.cases[n]));
    bool good = true;
    for (const X86Module* module : {&whole_module, &live_module}) {
        if (!module->function_count) { std::printf("%s: live_flags changes nothing in this suite\n", name.c_str()); continue; }
        Runner runner;
        if (!runner.ready()) { std::printf("no memory for the guest\n"); return 1; }
        const uint32_t* const begin = have ? reinterpret_cast<const uint32_t*>(suite.answers.data() + sizeof(Answers)) : nullptr;
        const uint32_t* const end = have ? reinterpret_cast<const uint32_t*>(suite.answers.data() + suite.answers.size()) : nullptr;
        good = runner.run(suite, *module, begin, end) && good;
        std::printf("%s, %s flags: %u cases, %u instructions, %lld runs %s, %lld faults, %lld one unit away, %lld left out by a rule, %lld not run by the oracle, %d cases wrong\n", name.c_str(), module == &whole_module ? "all" : "live",
                    unsigned(suite.header->cases), unsigned(names.size()), runner.runs, have ? "compared" : "without answers", runner.faults, runner.almost, runner.skipped, runner.elsewhere, runner.wrong);
        for (const auto& [instruction, count] : runner.wrong_by_name) std::printf("    %s: %d\n", instruction.c_str(), count);
        if (runner.almost * 100 > runner.runs) { std::printf("    too many results that are only nearly right\n"); good = false; }
        good = good && runner.wrong == 0;
    }
    if (name != "sequences") {
        std::string line = "   ";
        for (const std::string& n : names) { if (line.size() + n.size() > 180) { std::printf("%s\n", line.c_str()); line = "   "; } line += " " + n; }
        std::printf("%s\n", line.c_str());
    }
    if (!good) return 1;
    if (have) return 0;
#if defined(__x86_64__) || defined(_M_X64)
    if (std::getenv("CI")) { std::printf("the oracle was not built on a machine that is tested to run it: see the messages of CMake\n"); return 1; }
#endif
    std::printf("skipped: no 32-bit x86 program runs here, and NUE_X86_EXPECTED names no answers\n");
    return 77;
}
