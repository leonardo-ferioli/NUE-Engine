// Runs one invocation of a SPIR-V module on the CPU: what lets a shader translator be tested for its results, on a machine without a graphics card. Slow and exact;
// it knows the instructions of module.hpp and says so when it meets another. Derivatives are 0 unless the caller gives them.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::spirv {

using Vec4 = std::array<float, 4>;
using Bits4 = std::array<uint32_t, 4>;       // integers, or the bits of floats

struct SampleRequest {
    uint32_t texture = 0, sampler = 0;       // binding numbers (the same for a combined image and sampler)
    Vec4 at{};                               // coordinates, layer after them
    float lod = 0, bias = 0, reference = 0;
    bool fetch = false;                      // OpImageFetch: `at` holds whole texels
    bool compare = false, has_lod = false;
};

struct Invocation {
    // ---- in
    std::map<uint32_t, Bits4> inputs;                                // by location
    std::map<uint32_t, Bits4> builtins;                              // by BuiltIn: BiVertexIndex, BiFragCoord, BiFrontFacing ...
    std::map<uint32_t, std::vector<std::byte>> buffers;              // uniform and storage buffers by binding; storage buffers are written here
    std::function<Vec4(const SampleRequest&)> sample;                // textures; absent: every texel is 0
    // ---- out
    std::map<uint32_t, Bits4> outputs;                               // by location
    Vec4 position{};
    float point_size = 1, depth = -1;                                // depth: -1 when the shader does not write it
    std::vector<float> clip_distance;
    bool discarded = false;
};

class Evaluator {
public:
    Evaluator();
    ~Evaluator();
    bool load(std::span<const uint32_t> words, std::string* error = nullptr);     // checks the structure too: types, ids defined before use, terminated blocks
    bool run(Invocation& invocation, std::string* error = nullptr);               // false: an instruction it does not know, or a loop without end
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::spirv
