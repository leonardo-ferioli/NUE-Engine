// What a shader says about its surroundings: the entry point and its modes, the variables it shares with the stages around it, the bindings of its resources.
#include "check/check.hpp"

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint32_t bit(uint32_t model) { return 1u << model; }
constexpr uint32_t kV = bit(kVertex), kG = bit(kGeometry), kF = bit(kFragment), kC = bit(kCompute);

struct BuiltInRule { uint32_t builtin, in, out; Kind kind; uint32_t count; };    // models that may read it, that may write it; count 0: an array
constexpr BuiltInRule kBuiltIns[] = {
    {BiPosition, kG, kV | kG, Kind::Float, 4}, {BiPointSize, kG, kV | kG, Kind::Float, 1}, {BiClipDistance, kG | kF, kV | kG, Kind::Float, 0},
    {BiCullDistance, kG | kF, kV | kG, Kind::Float, 0}, {BiPrimitiveId, kG | kF, kG, Kind::Int, 1}, {BiInvocationId, kG, 0, Kind::Int, 1}, {BiLayer, kF, kV | kG, Kind::Int, 1},
    {BiViewportIndex, kF, kV | kG, Kind::Int, 1}, {BiFragCoord, kF, 0, Kind::Float, 4}, {BiPointCoord, kF, 0, Kind::Float, 2}, {BiFrontFacing, kF, 0, Kind::Bool, 1},
    {BiSampleId, kF, 0, Kind::Int, 1}, {BiSamplePosition, kF, 0, Kind::Float, 2}, {BiSampleMask, kF, kF, Kind::Int, 0}, {BiFragDepth, 0, kF, Kind::Float, 1},
    {BiHelperInvocation, kF, 0, Kind::Bool, 1}, {BiNumWorkgroups, kC, 0, Kind::Int, 3}, {BiWorkgroupId, kC, 0, Kind::Int, 3}, {BiLocalInvocationId, kC, 0, Kind::Int, 3},
    {BiGlobalInvocationId, kC, 0, Kind::Int, 3}, {BiLocalInvocationIndex, kC, 0, Kind::Int, 1}, {BiVertexIndex, kV, 0, Kind::Int, 1}, {BiInstanceIndex, kV, 0, Kind::Int, 1},
    {BiBaseVertex, kV, 0, Kind::Int, 1}, {BiBaseInstance, kV, 0, Kind::Int, 1},
};

std::string builtin_name(uint32_t b) {
    const char* name = isa::name_of('b', b);
    return name ? name : "built-in variable " + std::to_string(b);
}

void entry_point(const Program& p) {
    const auto wrong = [&](const std::string& text) { fail(p.entry_at, "OpEntryPoint: " + text); };
    if (p.model != kVertex && p.model != kGeometry && p.model != kFragment && p.model != kCompute) {
        const char* name = isa::name_of('E', p.model);
        wrong("execution model " + (name ? std::string(name) : std::to_string(p.model)) + " is not known to the evaluator");
    }
    const Routine& r = p.routines[p.entry];
    if (!r.parameters.empty() || p.type(r.returns).kind != Kind::Void) wrong(p.show(r.id) + " has parameters or returns a value");
    std::set<Id> seen;
    for (const Id id : p.interface) {
        const Variable* v = p.variable(id);
        if (!v) wrong(p.show(id) + " in its interface is no global variable");
        if (v->storage != Input && v->storage != Output && p.version < 0x10400) wrong(p.show(id) + " in its interface is neither an input nor an output");
        if (!seen.insert(id).second) wrong(p.show(id) + " is twice in its interface");
    }
    if (p.model == kFragment && !p.modes.contains(7)) wrong("a fragment shader without the execution mode OriginUpperLeft");
    if (p.model == kCompute && !p.modes.contains(17)) wrong("a compute shader without the execution mode LocalSize");
    for (const Variable& v : p.variables)
        for (const Leaf& l : v.leaves)
            if (l.builtin == BiFragDepth && v.storage == Output && !p.modes.contains(12)) wrong("the shader writes FragDepth without the execution mode DepthReplacing");
    std::vector<isa::Piece> pieces;
    for (const Routine& each : p.routines)
        for (const Instruction& in : each.code)
            each_id(p, in, pieces, [&](Id id) {
                const Variable* v = p.variable(id);
                if (v && (v->storage == Input || v->storage == Output) && !seen.contains(id)) fail(in, p.show(id) + " is not in the interface of the entry point");
            });
}

void builtin(const Program& p, const Variable& v, const Leaf& l) {
    const auto wrong = [&](const std::string& text) { fail(l.at, "OpVariable: " + p.show(v.id) + ": " + text); };
    for (const BuiltInRule& rule : kBuiltIns) {
        if (rule.builtin != l.builtin) continue;
        if (!((v.storage == Input ? rule.in : rule.out) & bit(p.model)))
            wrong(builtin_name(l.builtin) + (v.storage == Input ? " is no input of this kind of shader" : " is no output of this kind of shader"));
        const bool per_vertex = p.model == kGeometry && v.storage == Input;        // an array of them, one for each vertex
        if (l.kind != rule.kind || (rule.count && l.count != rule.count && !per_vertex)) wrong("it holds a " + p.describe(v.type) + ", which " + builtin_name(l.builtin) + " is not");
        return;
    }
    wrong(builtin_name(l.builtin) + " is not known to the evaluator");
}

// Inputs and outputs: a location or a built-in variable for each piece, and no component of a location twice.
void stages(const Program& p) {
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> used;                        // storage and index, location -> components
    for (const Variable& v : p.variables) {
        const auto wrong = [&](const std::string& text) { fail(v.at, "OpVariable: " + p.show(v.id) + ": " + text); };
        const Decorations& d = p.decoration(v.id);
        if (d.builtin != kNone && d.location != kNone) wrong("it has a Location and is a built-in variable");
        for (const Leaf& l : v.leaves) {
            if (l.builtin != kNone) { builtin(p, v, l); continue; }
            if (l.location == kNone) wrong("it has neither a Location nor a BuiltIn");
            if (l.kind != Kind::Int && l.kind != Kind::Float) wrong("a " + p.describe(v.type) + " cannot go from one stage to the next");
            if (l.component + l.count > 4) wrong(std::to_string(l.count) + " components from component " + std::to_string(l.component) + " on are more than a location has");
            if (p.model == kFragment && v.storage == Input && l.kind == Kind::Int && !d.flat && p.type(v.type).kind != Kind::Struct) wrong("an input of integers without Flat");
            if (p.model == kGeometry && v.storage == Input) continue;                 // arrays of the vertices: the same locations again
            uint32_t& mask = used[{v.storage | l.index << 8, l.location}];
            const uint32_t mine = ((1u << l.count) - 1) << l.component;
            if (mask & mine) wrong("another variable has location " + std::to_string(l.location) + " already");
            mask |= mine;
        }
    }
}

void bindings(const Program& p) {
    struct Seen { uint32_t set; bool buffer; };
    std::multimap<uint32_t, Seen> seen;
    for (const Variable& v : p.variables) {
        const bool buffer = v.storage == Uniform || v.storage == StorageBuffer;
        if (!buffer && v.storage != UniformConstant) continue;
        const auto wrong = [&](const std::string& text) { fail(v.at, "OpVariable: " + p.show(v.id) + ": " + text); };
        const Type* t = &p.type(v.type);
        if (buffer) {
            if (t->kind == Kind::Array || t->kind == Kind::RuntimeArray) wrong("arrays of buffers are not known to the evaluator");
            if (t->kind != Kind::Struct) wrong("a buffer is a struct, not a " + p.describe(v.type));
            if (v.storage == Uniform ? t->block == t->buffer_block : !t->block || t->buffer_block) wrong("its struct is not decorated as a Block" + std::string(v.storage == Uniform ? " or a BufferBlock" : ""));
        } else {
            while (t->kind == Kind::Array) t = &p.type(t->element);
            if (!is_opaque(*t)) wrong("a " + p.describe(v.type) + " in storage class UniformConstant");
        }
        if (v.binding == kNone) wrong("it has no Binding");
        if (v.set == kNone) wrong("it has no DescriptorSet");
        for (auto [it, end] = seen.equal_range(v.binding); it != end; ++it) {
            if (it->second.set != v.set && it->second.buffer == buffer) wrong("binding " + std::to_string(v.binding) + " is in two descriptor sets; the evaluator tells them apart by the binding alone");
            if (it->second.set == v.set && it->second.buffer != buffer) wrong("binding " + std::to_string(v.binding) + " is a buffer and an image");
        }
        seen.emplace(v.binding, Seen{v.set, buffer});
    }
}

}  // namespace

void check_interface(const Program& p) {
    entry_point(p);
    stages(p);
    bindings(p);
}

}  // namespace nue::legacy::spirv::detail
