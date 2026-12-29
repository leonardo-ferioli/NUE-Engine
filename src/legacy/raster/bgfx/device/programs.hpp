// The pixel programs of a layer as programs of bgfx. Translated when they are made, so that a program that does not work says so there; bgfx has room for a few hundred at a time, so the ones that rest
// are kept as bytes and made again.
#pragma once

#include "../shader/container.hpp"

#include <bgfx/bgfx.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace nue::legacy::raster::gpu {

class Programs {
public:
    Programs();
    ~Programs() { stop(); }
    // Makes the vertex stage, and the names under which the stages find their data.
    bool start(shader::Target target, uint32_t limit, std::string& error);
    void stop();

    // The program must have passed check(). 0 with the reason in `error` when it cannot be translated.
    uint32_t add(const PixelProgram& program, std::string& error);
    bool remove(uint32_t id);
    // What has to be known before a draw. Null: no such program.
    struct Facts { uint32_t constants = 0; uint8_t textures = 0; bool target = false; };
    const Facts* find(uint32_t id) const;

    struct Ready {
        bgfx::ProgramHandle handle = BGFX_INVALID_HANDLE;
        const spirv::PixelModule* module = nullptr;            // which stages it reads, and what goes into its block
    };
    // `bias`: the variant that adds the bias itself. An invalid handle: `error` says why, or bgfx has no room until the frame is over (`full`).
    Ready ready(uint32_t id, bool bias, bool& full, std::string& error);

    bgfx::UniformHandle vertex_block() const { return vertex_block_; }
    bgfx::UniformHandle pixel_block() const { return pixel_block_; }
    bgfx::UniformHandle texture(uint32_t stage) const { return textures_[stage]; }
    bgfx::UniformHandle fetched(uint32_t stage) const { return fetched_[stage]; }     // OpenGL's second name for it; invalid elsewhere

private:
    struct Variant {
        spirv::PixelModule module;
        std::vector<uint8_t> bytes;                            // the container; empty: not translated yet
        bgfx::ProgramHandle handle = BGFX_INVALID_HANDLE;
        uint64_t used = 0;
        bool failed = false;
    };
    struct Entry {
        PixelProgram program;
        Facts facts;
        uint64_t hash = 0;
        uint32_t count = 0;                                    // how often a layer made it
        Variant plain, biased;
    };
    bool translate(const PixelProgram& program, bool bias, Variant& to, std::string& error) const;
    void drop(Variant& v);
    void make_way();

    shader::Target target_ = shader::Target::spirv;
    uint32_t limit_ = 0, live_ = 0, next_ = 1;
    uint64_t clock_ = 0;
    std::unordered_map<uint32_t, Entry> entries_;
    std::unordered_map<uint64_t, uint32_t> by_hash_;
    bgfx::ShaderHandle vertex_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle vertex_block_ = BGFX_INVALID_HANDLE, pixel_block_ = BGFX_INVALID_HANDLE, textures_[spirv::kStages], fetched_[spirv::kStages];
};

}  // namespace nue::legacy::raster::gpu
