// Runs one invocation of a SPIR-V module on the CPU: what lets a shader translator be tested for its results, on a machine without a graphics card. Slow and exact;
// it knows the instructions of module.hpp and says so when it meets another. Derivatives are 0 unless the caller gives them: run_quad() takes them from four pixels
// that lie next to each other.
//
//   Evaluator e; std::string error;
//   CHECK(e.load(words, &error));             // "word 214: OpFAdd: operand 2 is a vec3 of float, not a vec4 of float"
//   Invocation pixel;
//   pixel.inputs[0] = {f(0.5f), f(0.25f)};    // bits of floats
//   pixel.buffers[0] = bytes_of(uniforms);
//   CHECK(e.run(pixel, &error));
//   CHECK(pixel.outputs[0] == expected);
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
    // What only some shaders ask for.
    bool gather = false;                     // four texels are wanted, one component of each, in the order of the instruction: (0,1), (1,1), (1,0), (0,0)
    bool storage = false;                    // OpImageRead and OpImageWrite: `at` holds whole texels
    bool has_gradient = false;               // dx, dy: the shader's own, or the differences between the pixels of a quad
    Vec4 dx{}, dy{};
    std::array<int32_t, 3> offset{};         // in texels
    uint32_t component = 0;                  // of a gather
    uint32_t sample = 0;                     // of a multisampled image
    uint32_t texture_index = 0, sampler_index = 0;    // in an array of them
    uint32_t dimension = 1;                  // 0 1D, 1 2D, 2 3D, 3 cube, 4 rectangle (coordinates in texels), 5 buffer
    bool arrayed = false;
};

struct ImageSize { uint32_t width = 1, height = 1, depth = 1, layers = 1, levels = 1, samples = 1; };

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

    // ---- in, for shaders that need more
    std::function<Bits4(const SampleRequest&)> sample_integers;      // textures of integers; absent: what `sample` returns, made whole numbers
    std::function<void(const SampleRequest&, const Bits4&)> store;   // OpImageWrite
    std::map<uint32_t, ImageSize> images;                            // by binding, for the instructions that ask how large an image is
    uint64_t step_limit = 4'000'000;                                 // instructions; more is taken for a loop without an end
    bool robust = false;                                             // reading outside a buffer gives 0 and writing there does nothing, as with Vulkan's robustBufferAccess. Otherwise run() fails and says where
    // ---- out, for shaders that do more
    std::map<uint32_t, Bits4> second_outputs;                        // by location: those with Index 1, the second colour of dual-source blending
    std::map<uint32_t, Bits4> builtin_outputs;                       // by BuiltIn, those without a member above: BiLayer, BiSampleMask, BiCullDistance ...
    std::map<uint32_t, uint32_t> written;                            // by location of `outputs`: a bit for each component that some instruction stored
    std::vector<std::string> undefined;                              // the first things it did whose result SPIR-V leaves open (a shift by 32, a division of integers by 0, a
                                                                     // float that does not fit its integer): run() goes on with what most hardware answers. A test may want this empty
};

class Evaluator {
public:
    Evaluator();
    ~Evaluator();
    bool load(std::span<const uint32_t> words, std::string* error = nullptr);     // checks the structure too: types, ids defined before use, terminated blocks
    bool run(Invocation& invocation, std::string* error = nullptr);               // false: an instruction it does not know, or a loop without end
    // Four pixels, (x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1), side by side: derivatives and the level of detail of textures come from their differences.
    bool run_quad(std::array<Invocation, 4>& quad, std::string* error = nullptr);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::spirv
