// What --fast is for: the loops of make_benchmark.cpp by the ordinary translation, by the one of --fast, and by --fast with the functions in `plain_memory`,
// which makes a difference on ARM64 only. The results have to be the same; the times are printed and judged by nobody.
#include "nue_test.h"
#include "support/host.hpp"

#include "benchmark_places.h"
#include "fast.h"
#include "plain.h"
#include "unordered.h"

#include <algorithm>
#include <chrono>
#include <vector>

using nue::x64test::Guest;

namespace {

X64Function* function_of(const X64Module& module, uint64_t rva) {
    for (uint32_t i = 0; i < *module.function_count; ++i) if (module.functions[i].rva == rva) return module.functions[i].function;
    return nullptr;
}

struct Work {
    alignas(32) uint32_t words[1024];
    alignas(32) float vectors[256][4], matrix[4][4];
    Work() {
        uint32_t v = 2463534242u;
        for (uint32_t& w : words) { v ^= v << 13; v ^= v >> 17; v ^= v << 5; w = v; }
        for (unsigned i = 0; i < 256; ++i) for (unsigned n = 0; n < 4; ++n) vectors[i][n] = float(i) * 0.25f + float(n);
        const float turn[4][4] = {{0.8f, 0.6f, 0, 0}, {-0.6f, 0.8f, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        std::memcpy(matrix, turn, sizeof turn);
    }
};

// Calls `target` with up to three arguments and returns the best of five times in milliseconds; `work` afterwards is what the last run left, `result` its rax.
double milliseconds(X64Function* target, Work& work, uint64_t (*arguments)(Work&, unsigned), uint64_t& result) {
    double best = 1e9;
    for (int run = 0; run < 5; ++run) {
        work = Work();
        Guest g;
        const nue::legacy::x64::HostFloatMode keep;
        nue::legacy::x64::apply_mxcsr(g.c.mxcsr);
        g.c.r[X64_RDI] = arguments(work, 0);
        g.c.r[X64_RSI] = arguments(work, 1);
        g.c.r[X64_RDX] = arguments(work, 2);
        const auto start = std::chrono::steady_clock::now();
        target(g.c);
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        result = g.c.r[X64_RAX];
    }
    return best;
}

void compare(const char* name, uint64_t rva, bool returns, uint64_t (*arguments)(Work&, unsigned)) {
    static Work work[3];
    double times[3] = {};
    uint64_t results[3] = {};
    unsigned i = 0;
    for (const X64Module* module : {&plain_module, &fast_module, &unordered_module}) {
        X64Function* const function = function_of(*module, rva);
        CHECK(function != nullptr);
        if (!function) return;
        times[i] = milliseconds(function, work[i], arguments, results[i]);
        if (returns) CHECK_EQ(results[i], results[0]);
        CHECK(std::memcmp(&work[i], &work[0], sizeof work[0]) == 0);
        ++i;
    }
    std::printf("%-8s  %8.2f ms, --fast %8.2f ms (%.2f times as fast), with plain_memory %8.2f ms. Compared with each other: the same results\n",
                name, times[0], times[1], times[0] / times[1], times[2]);
}

uint64_t of(void* p) { return reinterpret_cast<uint64_t>(p); }

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    compare("integers", k_integers, true, [](Work& w, unsigned i) -> uint64_t { return i == 0 ? of(w.words) : 8000; });
    compare("floats", k_floats, false, [](Work& w, unsigned i) -> uint64_t { return i == 0 ? of(w.vectors) : i == 1 ? of(w.matrix) : 20000; });
    compare("calls", k_calls, true, [](Work&, unsigned) -> uint64_t { return 30; });
    compare("jumps", k_jumps, true, [](Work&, unsigned) -> uint64_t { return 10000000; });       // it would not end if each kept a frame of the host's stack
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
