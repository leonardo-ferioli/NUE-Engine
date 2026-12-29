#include "cross.hpp"

#include "../spirv/bindings.hpp"

#include "spirv_glsl.hpp"
#include "spirv_hlsl.hpp"
#include "spirv_msl.hpp"

#include <exception>

namespace nue::legacy::raster::shader {

namespace {

namespace sv = nue::legacy::raster::spirv;

spv::ExecutionModel model(sv::Model stage) { return stage == sv::Model::vertex ? spv::ExecutionModelVertex : spv::ExecutionModelFragment; }

std::string hlsl(const sv::Words& module, sv::Model stage) {
    spirv_cross::CompilerHLSL compiler(module);
    spirv_cross::CompilerHLSL::Options options;
    options.shader_model = 50;
    options.point_size_compat = true;                          // the size of a point is always 1 there: leave out what sets it
    compiler.set_hlsl_options(options);
    // Vulkan's places become b0, t0.. and s0..
    auto bind = [&](uint32_t from, uint32_t to) {
        spirv_cross::HLSLResourceBinding b;
        b.stage = model(stage);
        b.binding = from;
        b.cbv.register_binding = b.srv.register_binding = b.sampler.register_binding = to;
        compiler.add_hlsl_resource_binding(b);
    };
    bind(stage == sv::Model::vertex ? sv::kVertexBlock : sv::kPixelBlock, 0);
    for (uint32_t n = 0; n < sv::kStages; ++n) {
        bind(sv::kFirstTexture + n, n);
        bind(sv::kFirstSampler + n, n);
    }
    if (stage == sv::Model::vertex) {                          // the semantics of bgfx's input layouts
        static const char* const names[] = {"POSITION0", "COLOR0", "COLOR1", "TEXCOORD0", "TEXCOORD1"};
        for (uint32_t n = 0; n < 5; ++n) compiler.add_vertex_attribute_remap({n, names[n]});
    }
    return compiler.compile();
}

std::string glsl(const sv::Words& module, bool es) {
    spirv_cross::CompilerGLSL compiler(module);
    auto options = compiler.get_common_options();
    options.es = es;
    options.version = es ? 310 : 430;
    options.fragment.default_float_precision = options.fragment.default_int_precision = spirv_cross::CompilerGLSL::Options::Highp;
    options.enable_420pack_extension = false;
    compiler.set_common_options(options);
    // A block becomes an array of vec4 with the block's name: bgfx sets uniforms by name.
    for (const auto& block : compiler.get_shader_resources().uniform_buffers) compiler.flatten_buffer_block(block.id);
    // OpenGL has a texture and its sampler in one. A fetch has no sampler, so it gets one that stands for none; a texture that is read both ways has two names then, on the same stage.
    const uint32_t none = compiler.build_dummy_sampler_for_combined_images();
    compiler.build_combined_image_samplers();
    for (const auto& both : compiler.get_combined_image_samplers()) {
        const uint32_t stage = compiler.get_decoration(both.image_id, spv::DecorationBinding) - sv::kFirstTexture;
        compiler.set_name(both.combined_id, (none != 0 && uint32_t(both.sampler_id) == none ? "s_fetch" : "s_tex") + std::to_string(stage));
    }
    return compiler.compile();
}

std::string msl(const sv::Words& module, sv::Model stage) {
    spirv_cross::CompilerMSL compiler(module);
    auto options = compiler.get_msl_options();
    options.set_msl_version(2, 0);
    compiler.set_msl_options(options);
    auto bind = [&](uint32_t from, uint32_t to) {
        spirv_cross::MSLResourceBinding b;
        b.stage = model(stage);
        b.binding = from;
        b.msl_buffer = b.msl_texture = b.msl_sampler = to;
        compiler.add_msl_resource_binding(b);
    };
    bind(stage == sv::Model::vertex ? sv::kVertexBlock : sv::kPixelBlock, 0);
    for (uint32_t n = 0; n < sv::kStages; ++n) {
        bind(sv::kFirstTexture + n, n);
        bind(sv::kFirstSampler + n, n);
    }
    // bgfx looks for the uniforms among the members of an argument with this name, in a function with this name.
    for (const auto& block : compiler.get_shader_resources().uniform_buffers) {
        compiler.set_name(block.id, "_mtl_u");
        compiler.set_name(block.base_type_id, "RasterConstants");
    }
    compiler.rename_entry_point("main", "xlatMtlMain", model(stage));
    return compiler.compile();
}

}  // namespace

const char* language_name(Language language) {
    switch (language) {
        case Language::hlsl: return "HLSL";
        case Language::glsl: return "GLSL";
        case Language::glsl_es: return "GLSL ES";
        case Language::msl: return "MSL";
    }
    return "?";
}

bool cross(const sv::Words& module, sv::Model stage, Language language, std::string& text, std::string& error) {
    try {
        switch (language) {
            case Language::hlsl: text = hlsl(module, stage); break;
            case Language::glsl: text = glsl(module, false); break;
            case Language::glsl_es: text = glsl(module, true); break;
            case Language::msl: text = msl(module, stage); break;
        }
        return true;
    } catch (const std::exception& e) {
        error = std::string(language_name(language)) + ": " + e.what();
        return false;
    }
}

}  // namespace nue::legacy::raster::shader
