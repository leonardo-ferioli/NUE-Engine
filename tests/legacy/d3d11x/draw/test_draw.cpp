// The drawings of drawings.cpp on NUE's bgfx, compared with the Direct3D 11 of the PC. Without NUE's bgfx: the driver against WARP, which tests the drawings themselves.
//   NUE_D3D11X_REFERENCE=warp   compare with Microsoft's software renderer instead of the driver
//   NUE_D3D11X_DUMP=<folder>    writes the images that differ
#include "draw/candidate.hpp"
#include "draw/d3d11_gpu.hpp"
#include "draw/harness.hpp"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <thread>

using namespace d3d11x_test;

static void dump(const char* folder, const std::string& file, const Image& i) {
    std::ofstream f(std::string(folder) + "/" + file + "_" + std::to_string(i.width) + "x" + std::to_string(i.height) + "_f" + std::to_string(uint32_t(i.format)) + ".bin", std::ios::binary);
    f.write(reinterpret_cast<const char*>(i.bytes.data()), std::streamsize(i.bytes.size()));
}

// Fences, queries and values that follow submissions with nothing in them, and flushes that submit nothing: none of them may come early or never.
static void sync_without_work(Gpu& gpu) {
    const ResourceId a{1}, b{2};
    ResourceDesc d;
    d.width = 1 << 20; d.bind = BindVertexBuffer;
    CHECK(gpu.create_resource(a, d, {}));
    d.usage = Usage::Staging; d.bind = 0; d.cpu_access = 0x20000;
    CHECK(gpu.create_resource(b, d, {}));
    const auto until = [](const auto& done) {
        for (int i = 0; i < 5000; ++i) { if (done()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        return false;
    };
    std::vector<uint32_t> data(d.width / 4);
    volatile uint64_t value = 0;
    for (uint32_t round = 1; round <= 40; ++round) {
        std::ranges::fill(data, round);
        if (round % 3) { gpu.update(a, 0, nullptr, {std::as_bytes(std::span(data)), 0, 0}); gpu.copy_resource(b, a); }
        const uint32_t expected = round % 3 ? round : round - 1;
        if (round % 2) gpu.flush();
        const uint64_t f = gpu.insert_fence(), g = gpu.insert_fence();
        gpu.flush();
        if (round % 5 == 0) { gpu.wait_fence(g); CHECK(gpu.fence_done(f)); }
        CHECK(until([&] { return gpu.fence_done(g); })); CHECK(gpu.fence_done(f));
        gpu.write_when_done(const_cast<uint64_t*>(&value), round, 8);
        CHECK(until([&] { return value == round; }));
        const Mapped m = gpu.map(b, 0, MapType::Read, false);
        uint32_t seen = 0;
        if (m.bytes.size() >= 4) std::memcpy(&seen, m.bytes.data() + m.bytes.size() - 4, 4);
        CHECK_EQ(seen, expected);
        gpu.unmap(b, 0);
    }
    const QueryId q{1};
    CHECK(gpu.create_query(q, QueryType::Event));
    for (int i = 0; i < 3; ++i) {
        uint32_t done = 0;
        gpu.end_query(q); gpu.flush();
        CHECK(until([&] { return gpu.query_result(q, std::as_writable_bytes(std::span(&done, 1))); })); CHECK_EQ(done, 1u);
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string why;
    const char* r = std::getenv("NUE_D3D11X_REFERENCE");
    const auto reference = create_d3d11_gpu(r && !std::strcmp(r, "warp"), &why);
    if (!reference) { std::printf("skipped: %s\n", why.c_str()); return 77; }
    Candidate candidate;
    if (!candidate.open(&why)) { std::printf("skipped: %s\n", why.c_str()); return 77; }
    std::printf("%s against Direct3D 11\n", candidate.name());
    const char* folder = std::getenv("NUE_D3D11X_DUMP");
    for (const Drawing& d : drawings()) {
        if (argc > 1 && !std::strstr(d.name, argv[1])) continue;
        std::printf("[ test] %s\n", d.name);
        const auto log = [](const std::string& s) { std::printf("  %s\n", s.c_str()); };
        const Images a = d(*reference, log), b = d(candidate.fresh(log), log);
        candidate.done();
        CHECK_EQ(a.size(), b.size());
        for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
            const Difference x = compare(a[i], b[i], d.tolerance);
            const bool good = double(x.different) <= double(x.values) * d.allowed;
            std::printf("  %-20s %zu of %zu values differ, worst %.3g%s\n", a[i].name.c_str(), x.different, x.values, x.worst, good ? "" : "  <-- too much");
            CHECK(good);
            if (!good && folder) { dump(folder, std::string(d.name) + "_" + a[i].name + "_reference", a[i]); dump(folder, std::string(d.name) + "_" + a[i].name + "_ours", b[i]); }
        }
    }
    if (argc < 2 || std::strstr("sync without work", argv[1])) {
        std::printf("[ test] sync without work\n");
        sync_without_work(candidate.fresh([](const std::string& s) { std::printf("  %s\n", s.c_str()); }));
        candidate.done();
    }
    candidate.close();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
