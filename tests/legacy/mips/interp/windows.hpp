// Guest memory in which a program may touch a few windows and nothing else, and a host that answers anybody the same way: what the tests need to run functions on registers and memory made at random.
//
// Checked<M> is the memory M with everything outside the windows declared a device. So an access that goes astray arrives at the host, which notes it, instead of outside of the test's megabyte. Only interpreted code runs
// in it: what a function does with some registers is tried there first, and its translation runs only when that ended well.
#pragma once

#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/memory.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace nue::legacy::mips::test {

struct Window {
    uint32_t begin = 0, end = 0;                                         // offsets from `base`, multiples of 16
    bool has(uint32_t at) const { return at >= begin && at < end; }
    bool has_quad(uint32_t at) const { return at >= begin && at < end && end - at >= 16; }
};

template <class M> struct Checked : M {
    using Plain = M;
    static constexpr bool has_devices = true;
    static inline std::vector<Window> windows;
    static bool is_device(uint32_t address) {
        if (M::is_device(address)) return true;
        const uint32_t at = M::fold(address);
        for (const Window& w : windows) if (w.has_quad(at)) return false;
        return true;
    }
};

// The registers of a context by name, with their width: for comparing and for printing.
struct Field { const char* name; const void* data; size_t count, bytes; };
inline std::vector<Field> fields(const R3000Context& c) { return {{"pc", &c.pc, 1, 4}, {"r", c.r, 32, 4}, {"hi", &c.hi, 1, 4}, {"lo", &c.lo, 1, 4}, {"cop2_data", c.cop2_data, 32, 4}, {"cop2_control", c.cop2_control, 32, 4}}; }
inline std::vector<Field> fields(const Vr4300Context& c) {
    return {{"pc", &c.pc, 1, 4}, {"r", c.r, 32, 8}, {"hi", &c.hi, 1, 8}, {"lo", &c.lo, 1, 8}, {"f", c.f, 32, 8}, {"fcr31", &c.fcr31, 1, 4}, {"cop0_status", &c.cop0_status, 1, 4}, {"fr", &c.fr, 1, 1}, {"ll_bit", &c.ll_bit, 1, 1}};
}
inline std::vector<Field> fields(const R5900Context& c) {
    return {{"pc", &c.pc, 1, 4}, {"r", c.r, 32, 16}, {"hi", &c.hi, 1, 16}, {"lo", &c.lo, 1, 16}, {"f", c.f, 32, 4}, {"acc", &c.acc, 1, 4}, {"fcr31", &c.fcr31, 1, 4}, {"sa", &c.sa, 1, 4}, {"cop0_status", &c.cop0_status, 1, 4},
            {"vf", c.vf, 32, 16}, {"vacc", &c.vacc, 1, 16}, {"vi", c.vi, 16, 2}, {"vu_status", &c.vu_status, 1, 4}, {"vu_mac", &c.vu_mac, 1, 4}, {"vu_clip", &c.vu_clip, 1, 4}, {"vu_r", &c.vu_r, 1, 4}, {"vu_i", &c.vu_i, 1, 4},
            {"vu_q", &c.vu_q, 1, 4}, {"vu_p", &c.vu_p, 1, 4}, {"vu_cmsar0", &c.vu_cmsar0, 1, 4}, {"vu_fbrst", &c.vu_fbrst, 1, 4}, {"vu_tpc", &c.vu_tpc, 1, 4}, {"acc_over", &c.acc_over, 1, 1}, {"vacc_over", &c.vacc_over, 1, 1}};
}
inline std::vector<Field> fields(const AllegrexContext& c) {
    return {{"pc", &c.pc, 1, 4}, {"r", c.r, 32, 4}, {"hi", &c.hi, 1, 4}, {"lo", &c.lo, 1, 4}, {"f", c.f, 32, 4}, {"fcr31", &c.fcr31, 1, 4}, {"ll_bit", &c.ll_bit, 1, 4}, {"v", c.v, 128, 4}, {"vfpu_control", c.vfpu_control, 16, 4}};
}
// A register, the most significant byte first
inline std::string digits(const void* data, size_t bytes) {
    std::string s;
    char two[4];
    for (size_t k = bytes; k-- > 0;) {
        std::snprintf(two, sizeof two, "%02x", unsigned(static_cast<const uint8_t*>(data)[k]));
        s += two;
    }
    return s;
}
// What is different between two contexts: "r[5] 00000001 / 00000002, ...". Empty when nothing is.
template <class Context> std::string differences(const Context& a, const Context& b) {
    const std::vector<Field> x = fields(a), y = fields(b);
    std::string text;
    unsigned shown = 0;
    for (size_t k = 0; k < x.size(); ++k) for (size_t i = 0; i < x[k].count; ++i) {
        const uint8_t *p = static_cast<const uint8_t*>(x[k].data) + i * x[k].bytes, *q = static_cast<const uint8_t*>(y[k].data) + i * x[k].bytes;
        if (!std::memcmp(p, q, x[k].bytes) || ++shown > 8) continue;
        text += (text.empty() ? "" : ", ") + std::string(x[k].name) + (x[k].count > 1 ? "[" + std::to_string(i) + "]" : "") + " " + digits(p, x[k].bytes) + " / " + digits(q, x[k].bytes);
    }
    return text;
}

// Scrambles a number (the end of splitmix64): answers that look like anything and are the same in every run.
inline uint64_t mixed(uint64_t v) {
    v = (v ^ v >> 30) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ v >> 27) * 0x94D049BB133111EBull;
    return v ^ v >> 31;
}

// The host of both ways. It writes down everything that it is asked, with where the program goes on and what is in the registers, and its answers depend on nothing but how much it has been asked.
template <class Context, class M> class Recorder final : public Host<Context> {
public:
    struct Event {
        const char* what;
        uint32_t at, next;
        uint64_t value, registers;
        bool operator==(const Event& o) const { return !std::strcmp(what, o.what) && at == o.at && next == o.next && value == o.value && registers == o.registers; }
    };
    std::vector<Event> events;
    std::vector<Window> code;                                            // readable, but whoever writes there goes astray
    bool strayed = false, lost = false;
    uint8_t* memory = nullptr;
    const FunctionTable<Context>* table = nullptr;                       // of the translated code
    uint32_t back = 0;
    std::string unknown;                                                 // what the interpreter said about a word that it does not know

    void clear() { events.clear(); strayed = lost = false; unknown.clear(); }

    void run(Context& ctx, uint8_t* base, uint32_t until) override { table->run(ctx, base, until); }
    void missing(Context& ctx, uint8_t* base) override {
        if (table && table->enter(ctx, base)) return;
        lost = true;
        ctx.pc = back;
    }
    void checkpoint(Context& ctx, uint8_t*) override {                   // the time that a test gives is over: this program does not end
        lost = true;
        ctx.slice->left = INT64_MAX;
        ctx.pc = back;
    }
    void syscall(Context& ctx, uint8_t*, uint32_t pc, uint32_t code_) override {
        note("syscall", pc, ctx.pc, code_, digest(ctx));
        set32(ctx.r[2], uint32_t(answer()));
        if constexpr (requires { ctx.ll_bit; }) ctx.ll_bit = uint8_t(answer() >> 40 & 1);
    }
    void breakpoint(Context& ctx, uint8_t*, uint32_t pc, uint32_t code_) override { note("break", pc, ctx.pc, code_, digest(ctx)); }
    void trap(Context& ctx, uint8_t*, uint32_t pc) override { note("trap", pc, ctx.pc, 0, digest(ctx)); }
    void overflow(Context& ctx, uint8_t*, uint32_t pc) override { note("overflow", pc, ctx.pc, 0, digest(ctx)); }
    uint64_t cop0_read(Context&, unsigned reg) override { note("cop0_read", reg, 0, 0, 0); return answer(); }
    void cop0_write(Context&, unsigned reg, uint64_t value) override { note("cop0_write", reg, 0, value, 0); }
    void cop0(Context& ctx, uint8_t*, uint32_t pc, uint32_t word) override { note("cop0", pc, ctx.pc, word, digest(ctx)); }
    uint64_t cop2(Context&, uint8_t*, uint32_t pc, typename Host<Context>::Cop2 what, uint32_t reg, uint64_t value) override {
        note("cop2", pc, uint32_t(what) << 16 | reg, value, 0);
        return answer();
    }
    uint64_t device_read(Context&, uint32_t address, unsigned bytes) override {
        if (!M::is_device(address)) {
            const uint32_t at = M::fold(address);
            for (const Window& w : code) if (w.has_quad(at)) {
                switch (bytes) {
                case 1: return load_memory<M, uint8_t>(memory, address);
                case 2: return load_memory<M, uint16_t>(memory, address);
                case 4: return load_memory<M, uint32_t>(memory, address);
                default: return load_memory<M, uint64_t>(memory, address);
                }
            }
            strayed = true;
            return 0;
        }
        note("device_read", address, bytes, 0, 0);
        return answer();
    }
    void device_write(Context&, uint32_t address, uint64_t value, unsigned bytes) override {
        if (!M::is_device(address)) { strayed = true; return; }
        note("device_write", address, bytes, value, 0);
    }
    void unimplemented(Context&, uint32_t, const char* what) override { strayed = true; unknown = what; }

private:
    void note(const char* what, uint32_t at, uint32_t next, uint64_t value, uint64_t registers) { events.push_back({what, at, next, value, registers}); }
    uint64_t answer() const { return mixed(0x9E3779B97F4A7C15ull * (events.size() + 1)); }
    static uint64_t digest(const Context& ctx) {
        uint64_t h = 0;
        for (const auto& r : ctx.r) h = mixed(h ^ lo64(r));
        return h;
    }
};

}  // namespace nue::legacy::mips::test
