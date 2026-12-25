// The drawings of drawings.cpp on NUE's bgfx, compared with the Direct3D 11 of the PC. Without NUE's bgfx: the driver against WARP, which tests the drawings themselves.
//   NUE_D3D11X_REFERENCE=warp   compare with Microsoft's software renderer instead of the driver
//   NUE_D3D11X_DUMP=<folder>    writes the images that differ
#include "draw/candidate.hpp"
#include "draw/d3d11_gpu.hpp"
#include "draw/harness.hpp"
#include <fstream>

using namespace d3d11x_test;

static void dump(const char* folder, const std::string& file, const Image& i) {
    std::ofstream f(std::string(folder) + "/" + file + "_" + std::to_string(i.width) + "x" + std::to_string(i.height) + "_f" + std::to_string(uint32_t(i.format)) + ".bin", std::ios::binary);
    f.write(reinterpret_cast<const char*>(i.bytes.data()), std::streamsize(i.bytes.size()));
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
        Images a, b;
        { Device x(*reference, {log}); a = d.run(x); }
        { Device y(candidate.fresh(log), {log}); b = d.run(y); candidate.done(); }
        CHECK_EQ(a.size(), b.size());
        for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
            const Difference x = compare(a[i], b[i], d.tolerance);
            const bool good = double(x.different) <= double(x.values) * d.allowed;
            std::printf("  %-20s %zu of %zu values differ, worst %.3g%s\n", a[i].name.c_str(), x.different, x.values, x.worst, good ? "" : "  <-- too much");
            CHECK(good);
            if (!good && folder) { dump(folder, std::string(d.name) + "_" + a[i].name + "_reference", a[i]); dump(folder, std::string(d.name) + "_" + a[i].name + "_ours", b[i]); }
        }
    }
    candidate.close();
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() ? 1 : 0;
}
