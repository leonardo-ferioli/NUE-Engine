// Translates every shader of a pack (pack.hpp). Skipped without one.
#include "common.hpp"
#include "pack.hpp"
#include <atomic>
#include <map>
#include <mutex>
#include <thread>

int main() {
    Pack pack;
    if (!pack.load()) { std::printf("skipped: NUE_D3D11X_SHADER_PACK does not name a pack\n"); return 77; }
    const auto& shaders = pack.shaders;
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
