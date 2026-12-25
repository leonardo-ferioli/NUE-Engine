// Translates every shader of a pack the user made from their own copy of a game: repeated { u32 size, 12 bytes of name, the DXBC container }.
//   NUE_D3D11X_SHADER_PACK=<file> [NUE_D3D11X_SHADER_STEP=<every n-th shader>]
#include "common.hpp"
#include <atomic>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <thread>

int main() {
    const char* path = std::getenv("NUE_D3D11X_SHADER_PACK");
    if (!path) { std::printf("skipped: NUE_D3D11X_SHADER_PACK is not set\n"); return 77; }
    std::ifstream f(path, std::ios::binary);
    if (!f) { std::printf("cannot read %s\n", path); return 1; }
    const std::vector<char> all((std::istreambuf_iterator<char>(f)), {});
    const char* s = std::getenv("NUE_D3D11X_SHADER_STEP");
    const size_t step = s && std::atoi(s) > 0 ? size_t(std::atoi(s)) : 1;
    std::vector<std::span<const std::byte>> shaders;
    for (size_t at = 0, n = 0; at + 16 <= all.size(); ++n) {
        uint32_t size;
        std::memcpy(&size, all.data() + at, 4);
        if (size > all.size() - at - 16) break;
        if (n % step == 0) shaders.push_back(std::as_bytes(std::span(all.data() + at + 16, size)));
        at += 16 + size;
    }
    std::atomic<size_t> next{0}, done{0}, broken{0};
    std::map<std::string, size_t> errors;
    std::mutex mutex;
    const auto work = [&] {
        for (size_t i; (i = next++) < shaders.size();) {
            TranslatedShader out;
            const TranslateResult r = translate(shaders[i], {}, out);
            if (!r.ok) { std::lock_guard lock(mutex); ++errors[r.error]; continue; }
            ++done;
            broken += !well_formed(out);
        }
    };
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) threads.emplace_back(work);
    for (std::thread& t : threads) t.join();
    std::printf("%zu shaders, %zu translated, %zu malformed\n", shaders.size(), done.load(), broken.load());
    for (const auto& [why, n] : errors) std::printf("  %zu x %s\n", n, why.c_str());
    return shaders.empty() || broken || done * 1000 < shaders.size() * 999;   // one in a thousand may need something the translator does not have
}
