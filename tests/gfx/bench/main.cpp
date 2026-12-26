// Compares builds of bgfx: draw_bench <d3d11|d3d12|vulkan> <scene.dll>... [--rounds N]. All run in this one process and take turns, 60 frames each, so that the machine's clock, heat and other programs
// are the same for all of them. For every figure: the median over the rounds, and the median of the difference to the first build in the same round.
#define NOMINMAX
#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "bench.h"

namespace {
struct Build {
    std::string path;
#define X(result, name, arguments) result(*name) arguments = nullptr;
    BENCH_EXPORTS(X)
#undef X
    std::vector<double> rounds[4];
    double memory = 0;
};
const char* const kNames[] = { "render thread, submit (ms)", "render thread (Mcycles)", "whole process (Mcycles)", "encode (ms)" };
double median(std::vector<double> v) { if (v.empty()) return 0; std::sort(v.begin(), v.end()); return v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2; }
double commit() { PROCESS_MEMORY_COUNTERS_EX m = {}; m.cb = sizeof m; GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m); return double(m.PrivateUsage) / 1048576; }
double process_cycles() { ULONG64 c = 0; QueryProcessCycleTime(GetCurrentProcess(), &c); return double(c) * 1e-6; }
}  // namespace

int main(int argc, char** argv) {
    int rounds = 40;
    std::vector<Build> builds;
    for (int n = 2; n < argc; ++n) if (std::string(argv[n]) == "--rounds" && n + 1 < argc) rounds = std::atoi(argv[++n]); else { builds.emplace_back(); builds.back().path = argv[n]; }
    if (builds.empty()) { std::printf("draw_bench <d3d11|d3d12|vulkan> <scene.dll>... [--rounds N]\n"); return 1; }
    for (Build& b : builds) {
        char full[MAX_PATH] = {};
        GetFullPathNameA(b.path.c_str(), MAX_PATH, full, nullptr);
        const HMODULE m = LoadLibraryA(full);
        if (!m) { std::printf("%s: error %lu\n", full, GetLastError()); return 1; }
#define X(result, name, arguments) b.name = reinterpret_cast<decltype(b.name)>(GetProcAddress(m, #name));
        BENCH_EXPORTS(X)
#undef X
        const double before = commit();
        if (!b.bench_open(argv[1])) { std::printf("%s: %s does not start\n", full, argv[1]); return 1; }
        BenchFrame f;
        for (int n = 0; n < 60; ++n) b.bench_frame(&f);
        b.memory = commit() - before;
        std::printf("%-40s picture %08x, %.1f MB\n", b.path.c_str(), b.bench_picture(), b.memory);
        std::fflush(stdout);
    }
    constexpr int kFrames = 60, kSettle = 10;
    for (int r = 0; r < rounds; ++r) for (size_t k = 0; k < builds.size(); ++k) {
        Build& b = builds[(k + size_t(r)) % builds.size()];          // the order changes too
        std::vector<double> v[3];
        BenchFrame f;
        for (int n = 0; n < kSettle; ++n) b.bench_frame(&f);
        const double before = process_cycles();
        for (int n = 0; n < kFrames; ++n) {
            b.bench_frame(&f);
            v[0].push_back(f.submit_ms); v[1].push_back(f.render_mcycles); v[2].push_back(f.encode_ms);
        }
        b.rounds[2].push_back((process_cycles() - before) / kFrames);
        b.rounds[0].push_back(median(v[0])); b.rounds[1].push_back(median(v[1])); b.rounds[3].push_back(median(v[2]));
    }
    for (int i = 0; i < 4; ++i) {
        std::printf("%-28s", kNames[i]);
        for (size_t n = 0; n < builds.size(); ++n) {
            std::printf("  %8.3f", median(builds[n].rounds[i]));
            if (!n) continue;
            std::vector<double> d;
            for (int r = 0; r < rounds; ++r) d.push_back(100 * (builds[n].rounds[i][r] / builds[0].rounds[i][r] - 1));
            std::sort(d.begin(), d.end());
            std::printf(" (%+5.1f %%, half of the rounds %+.1f to %+.1f)", median(d), d[d.size() / 4], d[d.size() * 3 / 4]);
        }
        std::printf("\n");
    }
    for (Build& b : builds) b.bench_close();
    return 0;
}
