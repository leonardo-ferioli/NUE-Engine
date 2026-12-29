#include "programs.hpp"

#include "../spirv/vertex.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::raster::gpu {

namespace {

template <class Handle> void let_go(Handle& handle) {
    if (bgfx::isValid(handle)) bgfx::destroy(handle);
    handle = BGFX_INVALID_HANDLE;
}

// The longest block a pixel stage can have: every constant, the size of every texture, the bias.
constexpr uint16_t kMostVectors = uint16_t(PixelProgram::kMaxConstants + PixelProgram::kMaxSamplers + 1);

}  // namespace

Programs::Programs() {
    for (uint32_t n = 0; n < spirv::kStages; ++n) textures_[n] = fetched_[n] = BGFX_INVALID_HANDLE;
}

bool Programs::start(shader::Target target, uint32_t limit, std::string& error) {
    target_ = target;
    limit_ = std::max<uint32_t>(limit, 16);
    const std::vector<uint8_t> bytes = shader::pack_vertex(spirv::vertex_module(), target, error);
    if (bytes.empty()) return false;
    vertex_block_ = bgfx::createUniform(spirv::kVertexBlockName, bgfx::UniformType::Vec4, spirv::kVertexVectors);
    pixel_block_ = bgfx::createUniform(spirv::kPixelBlockName, bgfx::UniformType::Vec4, kMostVectors);
    const bool gl = target == shader::Target::glsl || target == shader::Target::glsl_es;
    for (uint32_t n = 0; n < spirv::kStages; ++n) {
        textures_[n] = bgfx::createUniform(shader::texture_name(n).c_str(), bgfx::UniformType::Sampler);
        if (gl) fetched_[n] = bgfx::createUniform(shader::texture_name(n, true).c_str(), bgfx::UniformType::Sampler);
    }
    vertex_ = bgfx::createShader(bgfx::copy(bytes.data(), uint32_t(bytes.size())));
    if (bgfx::isValid(vertex_)) return true;
    error = "bgfx does not take the vertex stage";
    return false;
}

void Programs::stop() {
    if (limit_ == 0) return;                                   // never started
    for (auto& [id, entry] : entries_) {
        drop(entry.plain);
        drop(entry.biased);
    }
    entries_.clear();
    by_hash_.clear();
    let_go(vertex_);
    let_go(vertex_block_);
    let_go(pixel_block_);
    for (uint32_t n = 0; n < spirv::kStages; ++n) {
        let_go(textures_[n]);
        let_go(fetched_[n]);
    }
    limit_ = 0;
}

bool Programs::translate(const PixelProgram& program, bool bias, Variant& to, std::string& error) const {
    to.module = spirv::translate(program, bias);
    to.bytes = shader::pack_pixel(to.module, target_, error);
    to.module.words = {};                                      // what it says is in the container now
    to.failed = to.bytes.empty();
    return !to.failed;
}

uint32_t Programs::add(const PixelProgram& program, std::string& error) {
    const uint64_t hash = program.hash();
    if (const auto known = by_hash_.find(hash); known != by_hash_.end()) {
        ++entries_[known->second].count;
        return known->second;
    }
    Entry entry;
    if (!translate(program, false, entry.plain, error)) return 0;
    entry.program = program;
    entry.facts = {program.constants(), program.samplers(), program.reads_target()};
    entry.hash = hash;
    entry.count = 1;
    const uint32_t id = next_++;
    entries_.emplace(id, std::move(entry));
    by_hash_.emplace(hash, id);
    return id;
}

bool Programs::remove(uint32_t id) {
    const auto it = entries_.find(id);
    if (it == entries_.end()) return false;
    if (--it->second.count > 0) return true;
    drop(it->second.plain);
    drop(it->second.biased);
    by_hash_.erase(it->second.hash);
    entries_.erase(it);
    return true;
}

const Programs::Facts* Programs::find(uint32_t id) const {
    const auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second.facts;
}

void Programs::drop(Variant& v) {
    if (!bgfx::isValid(v.handle)) return;
    bgfx::destroy(v.handle);                                   // after the frame that uses it
    v.handle = BGFX_INVALID_HANDLE;
    --live_;
}

void Programs::make_way() {
    while (live_ >= limit_) {
        Variant* oldest = nullptr;
        for (auto& [id, entry] : entries_) for (Variant* v : {&entry.plain, &entry.biased}) if (bgfx::isValid(v->handle) && (!oldest || v->used < oldest->used)) oldest = v;
        if (!oldest) return;
        drop(*oldest);
    }
}

Programs::Ready Programs::ready(uint32_t id, bool bias, bool& full, std::string& error) {
    full = false;
    const auto it = entries_.find(id);
    if (it == entries_.end()) return {};
    Variant& v = bias ? it->second.biased : it->second.plain;
    if (v.failed || (v.bytes.empty() && !translate(it->second.program, bias, v, error))) return {};
    v.used = ++clock_;
    if (!bgfx::isValid(v.handle)) {
        make_way();
        const bgfx::ShaderHandle pixel = bgfx::createShader(bgfx::copy(v.bytes.data(), uint32_t(v.bytes.size())));
        if (bgfx::isValid(pixel)) {
            v.handle = bgfx::createProgram(vertex_, pixel, false);
            bgfx::destroy(pixel);                              // the program keeps it
        }
        if (!bgfx::isValid(v.handle)) {
            full = true;
            error = "bgfx has no room for another program";
            return {};
        }
        ++live_;
    }
    return {v.handle, &v.module};
}

}  // namespace nue::legacy::raster::gpu
