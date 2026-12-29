// Runs the recompiled cases and compares the registers.
//
//   run <folder>             exit code 0: every check holds
#include "cases.hpp"
#include "guest.h"
#include "nue_legacy/arm/a64/run.hpp"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nue::legacy::arm;
using known_test::Run;
using known_test::Step;

namespace {

constexpr uint32_t kSaturated = 27;                                                 // the bit of FPSR
struct Stopped : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void stop(A64Context&, A64Stop why, uint64_t address, uint64_t what) {
    char text[96];
    std::snprintf(text, sizeof text, "stopped, %s at %" PRIx64 ", %" PRIx64, a64_stop_name(why), address, what);
    throw Stopped(text);
}
unsigned __int128 whole(uint64_t low, uint64_t high) { return (unsigned __int128)high << 64 | low; }

// The memory that a case sees. In Dynarmic's tests every address holds its own low byte, until something is written there; here that is so near the first address that a case
// has in a register, which stands on a multiple of 16.
class Memory {
public:
    static constexpr uint64_t kAround = 1024;
    void begin(const Run& run) {
        first_ = 0;
        for (const Step& s : run.before) if (s.kind == Step::Address) { first_ = s.low; break; }
        for (uint64_t k = 0; k < 2 * kAround; ++k) bytes_[k] = uint8_t(first_ + k - kAround);
    }
    uint8_t* at(uint64_t address, size_t count) {
        const uint64_t k = address - first_ + kAround;
        if (k > 2 * kAround || count > 2 * kAround - k) throw std::runtime_error("an address that is far from the first one");
        return bytes_ + k;
    }
    uint64_t here(uint64_t address) const { return uint64_t(reinterpret_cast<uintptr_t>(bytes_)) + address - first_ + kAround; }
private:
    alignas(16) uint8_t bytes_[2 * kAround];
    uint64_t first_ = 0;
};

class Test {
public:
    explicit Test(const std::filesystem::path& folder) {
        std::string error;
        if (!load(folder / "guest", program_, &error)) throw std::runtime_error(error);
        if (guest_module.code_hash != code_hash(program_)) throw std::runtime_error("the code is of another program");
        image_ = program_.segments[0].bytes;
        base_ = uint64_t(reinterpret_cast<uintptr_t>(image_.data()));
        host_.stop = &stop;
        code_.attach(guest_module, base_);
    }
    int run() {
        size_t words = 0, runs = 0;
        for (size_t k = 0; k < cases_.programs.size(); ++k) {
            const known_test::Program& p = cases_.programs[k];
            const A64Function f = code_.find(base_ + program_.functions[k].address);
            if (!f || program_.functions[k].name != "case_" + std::to_string(k)) throw std::runtime_error("no function for " + p.name);
            words += p.words.size();
            runs += p.runs.size();
            for (const Run& r : p.runs) one(p, r, f);
        }
        std::printf("%zu programs, %zu words, %zu runs, %zu checks, %zu wrong\n", cases_.programs.size(), words, runs, checks_, wrong_);
        std::printf("not checked, because a function returns: at which of its endless loops a program stopped, %u times\n", cases_.places);
        for (const known_test::LeftOut& l : cases_.left_out) std::printf("left out, %s: %s: %s\n", l.count ? std::to_string(l.count).c_str() : "a part", l.name.c_str(), l.why.c_str());
        return wrong_ != 0;
    }
private:
    void one(const known_test::Program& p, const Run& r, A64Function f) {
        a64_clear(c_, host_, code_);
        c_.x[31] = (uint64_t(reinterpret_cast<uintptr_t>(stack_.get())) + kStack - 256) & ~uint64_t(63);
        memory_.begin(r);
        for (const Step& s : r.before) before(s);
        std::string stopped;
        try { f(c_); } catch (const Stopped& e) { stopped = e.what(); }
        a64_mode::set(a64_mode::kUsual);                                            // what follows is not the guest's
        if (!stopped.empty()) return fail(p, r, stopped);
        for (const Step& s : r.after) after(p, r, s);
    }
    void before(const Step& s) {
        switch (s.kind) {
            case Step::X: c_.x[s.index] = s.low; break;
            case Step::V: c_.v[s.index] = whole(s.low, s.high); break;
            case Step::Address: c_.x[s.index] = memory_.here(s.low); break;
            case Step::Bytes: texts(s); break;
            case Step::Flags: c_.n = s.low >> 31 & 1; c_.z = s.low >> 30 & 1; c_.c = s.low >> 29 & 1; c_.o = s.low >> 28 & 1; break;
            case Step::Fpcr: a64_set_fpcr(c_, s.low); break;
            case Step::Fpsr: c_.fpsr = s.low; break;
            default: throw std::runtime_error("a step that sets nothing");
        }
    }
    // The bytes of a text are near an address that comes behind it in the list.
    void texts(const Step& s) { std::memcpy(memory_.at(s.low, s.text.size()), s.text.data(), s.text.size()); }

    void after(const known_test::Program& p, const Run& r, const Step& s) {
        char text[160];
        text[0] = 0;
        const auto differ = [&](const char* what, uint32_t n, uint64_t got, uint64_t wanted) {
            if (got != wanted) std::snprintf(text, sizeof text, "%s%u is %016" PRIx64 " and should be %016" PRIx64, what, n, got, wanted);
        };
        switch (s.kind) {
            case Step::X: differ("x", s.index, c_.x[s.index], s.low); break;
            case Step::V: {
                const uint64_t low = uint64_t(c_.v[s.index]), high = uint64_t(c_.v[s.index] >> 64);
                if (low != s.low || high != s.high)
                    std::snprintf(text, sizeof text, "v%u is %016" PRIx64 " %016" PRIx64 " and should be %016" PRIx64 " %016" PRIx64, s.index, high, low, s.high, s.low);
                break;
            }
            case Step::Address: differ("x", s.index, c_.x[s.index], memory_.here(s.low)); break;
            case Step::Bytes: if (std::memcmp(memory_.at(s.low, s.text.size()), s.text.data(), s.text.size())) std::snprintf(text, sizeof text, "memory at %" PRIx64 " is not the text", s.low); break;
            case Step::Long: { uint64_t v; std::memcpy(&v, memory_.at(s.low, 8), 8); differ("memory", 64, v, s.high); break; }
            case Step::Flags: differ("nzcv", 32, uint64_t(c_.n) << 31 | uint64_t(c_.z) << 30 | uint64_t(c_.c) << 29 | uint64_t(c_.o) << 28, s.low); break;
            case Step::Fpsr: differ("fpsr", 32, c_.fpsr, s.low); break;
            case Step::Saturated: differ("saturation, read into x", s.index, (s.index == 32 ? c_.fpsr : c_.x[s.index]) >> kSaturated & 1, s.low); break;
            default: throw std::runtime_error("a step that looks at nothing");
        }
        ++checks_;
        if (text[0]) fail(p, r, text);
    }
    void fail(const known_test::Program& p, const Run& r, const std::string& what) {
        if (++wrong_ > 40) return;
        std::printf("%s%s%s: %s\n", p.name.c_str(), r.name.empty() ? "" : ", ", r.name.c_str(), what.c_str());
        for (const Step& s : r.before) {
            if (s.kind == Step::X) std::printf("    x%u = %" PRIx64 "\n", s.index, s.low);
            else if (s.kind == Step::V) std::printf("    v%u = %016" PRIx64 " %016" PRIx64 "\n", s.index, s.high, s.low);
            else if (s.kind == Step::Fpcr) std::printf("    fpcr = %" PRIx64 "\n", s.low);
        }
    }

    static constexpr size_t kStack = 65536;
    const known_test::Cases cases_;
    nue::legacy::arm::Program program_;
    std::vector<uint8_t> image_;
    std::unique_ptr<uint8_t[]> stack_{new uint8_t[kStack]()};
    uint64_t base_ = 0;
    A64Host host_ = a64_default_host();
    A64Code code_;
    A64Context c_;
    Memory memory_;
    size_t checks_ = 0, wrong_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    try {
        const auto test = std::make_unique<Test>(argv[1]);
        return test->run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
