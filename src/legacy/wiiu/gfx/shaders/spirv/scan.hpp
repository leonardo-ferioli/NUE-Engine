// What a program uses, found before anything is written: registers that are chosen at run time, the size of its uniform blocks, textures and how they are read.
#pragma once
#include "shaders/microcode/program.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <set>

namespace nue::legacy::wiiu::latte::translation {

constexpr uint32_t kLargestBlock = 4096;                   // vec4s: 65536 bytes, what one uniform block has
constexpr uint32_t kLargestScratch = 1024;                 // vec4s for each pixel: more than that is no program of this console

struct Uses {
    bool indexed = false;                                  // some register is chosen at run time
    bool exports_depth = false;
    std::array<uint8_t, 2> first{};                        // channels of R0 and R1 that are read somewhere
    uint32_t textures = 0;                                 // a bit for each unit
    uint32_t file = 0;                                     // uniform registers: how many may be read
    std::map<uint32_t, uint32_t> blocks;                   // uniform blocks: how many vec4s may be read
    std::array<bool, 32> compared{};                       // texture units that are read with a comparison
    uint32_t scratch = 0;                                  // vec4s of the scratch buffer
    std::set<uint32_t> parameters;                         // parameters that are exported
};
void scan(const microcode::Program& program, Uses& uses);  // adds to `uses`

}  // namespace nue::legacy::wiiu::latte::translation
