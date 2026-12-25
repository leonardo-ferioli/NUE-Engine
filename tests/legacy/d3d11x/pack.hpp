// A pack of real shaders the user made from their own copy of a game: repeated { u32 size, 12 bytes of name, the DXBC container }. Never part of the repository.
//   NUE_D3D11X_SHADER_PACK=<file> [NUE_D3D11X_SHADER_STEP=<every n-th shader>]
#pragma once
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <span>
#include <vector>

namespace d3d11x_test {
struct Pack {
    std::vector<char> all;
    std::vector<std::span<const std::byte>> shaders;
    bool load() {   // false: no pack was named, or it cannot be read
        const char* path = std::getenv("NUE_D3D11X_SHADER_PACK");
        if (!path) return false;
        std::ifstream f(path, std::ios::binary);
        all.assign(std::istreambuf_iterator<char>(f), {});
        const char* s = std::getenv("NUE_D3D11X_SHADER_STEP");
        const size_t step = s && std::atoi(s) > 0 ? size_t(std::atoi(s)) : 1;
        for (size_t at = 0, n = 0; at + 16 <= all.size(); ++n) {
            uint32_t size;
            std::memcpy(&size, all.data() + at, 4);
            if (size > all.size() - at - 16) break;
            if (n % step == 0) shaders.push_back(std::as_bytes(std::span(all.data() + at + 16, size)));
            at += 16 + size;
        }
        return !shaders.empty();
    }
};
}
