// The DXBC -> SPIR-V translator, private part. One class; each file of this folder holds one subject:
//   translate.cpp  the driver: declarations first, then the instructions      interface.cpp  inputs, outputs, system values
//   operands.cpp   reading and writing registers                              alu.cpp        arithmetic, comparisons, bits, conversions
//   resources.cpp  b#, t#, s#, u#, g#: variables and bindings                  sampling.cpp   sample, gather, ld, queries
//   memory.cpp     raw and structured buffers, typed u#, atomics, barriers     flow.cpp       if, loop, switch, return, discard, emit
// Registers have no type in DXBC, so every register is a uvec4 variable and each instruction casts to what it needs: a bit pattern never passes through a
// float operation it does not belong to. The driver's compiler turns the variables into values.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "spirv/module.hpp"
#include <map>
#include <optional>

namespace nue::d3d11x {

enum class Num : uint8_t { F, U, I };

struct Unsupported { std::string what; };   // thrown inside the translator only; translate() turns it into an error

class Translator {
public:
    Translator(const dxbc::Shader& s, const TranslateOptions& o, TranslatedShader& out) : s_(s), o_(o), out_(out) {}
    void run();
    std::string where() const { return current_ ? " (opcode " + std::to_string(uint32_t(current_->op)) + ", word " + std::to_string(current_->offset) + ")" : std::string(); }

private:
    using Id = spv::Id;
    using Words = spv::Module::Words;
    using In = dxbc::Instruction;
    using Operand = dxbc::Operand;
    using Op = dxbc::Op;
    using OT = dxbc::OperandType;
    using Dim = dxbc::ResourceDim;

    [[noreturn]] static void fail(std::string what) { throw Unsupported{std::move(what)}; }

    // ---- types
    Id scalar(Num n) { return n == Num::F ? m_.t_float() : n == Num::U ? m_.t_uint() : m_.t_int(); }
    Id vec(Num n, uint32_t count) { return m_.t_vec(scalar(n), count); }
    Id cast(Id v, Num from, Num to, uint32_t count) { return from == to ? v : m_.bitcast(vec(to, count), vec(from, count), v); }
    Id splat(Id v, Num n, uint32_t count) { return count == 1 ? v : m_.construct(vec(n, count), Words(count, v)); }
    Id same(Id scalar_constant, uint32_t count, Num n) { return count == 1 ? scalar_constant : m_.constant(spv::OpConstantComposite, vec(n, count), Words(count, scalar_constant)); }
    static uint32_t bits(uint32_t mask) { uint32_t n = 0; for (; mask; mask &= mask - 1) ++n; return n; }

    // ---- operands.cpp
    struct Register { Id var = 0; bool array = false; uint32_t base = 0; };
    Id load(const Operand& o, uint32_t mask, Num n);                       // the components `mask` asks for, swizzled, with modifiers: a scalar or a vector
    Id load1(const Operand& o, Num n, uint32_t component = 0) { return load(o, 1u << component, n); }
    Id load_raw(const Operand& o, uint32_t mask);
    Id index_value(const dxbc::OperandIndex& ix);                          // uint
    Id pick(Id vec4, const std::array<uint8_t, 4>& swizzle, uint32_t mask, Num n);
    void store(const Operand& dst, Id value, Num n, bool saturate = false);   // value has as many components as the mask
    void store_masked(Id pointer, uint32_t mask, Id value);                // uvec4 variable
    void store_vec4(const Operand& dst, Id value4, Num n, const std::array<uint8_t, 4>& swizzle, bool saturate = false);
    Id register_pointer(const Operand& o);
    // r# are kept as values inside a block: read from the variable once, written back before the block ends.
    struct Live { Id value = 0; bool dirty = false; };
    Id temp_value(const Operand& o);
    void flush();
    const Register& find(const std::map<uint32_t, Register>& regs, const Operand& o, const char* what);

    // ---- interface.cpp
    void declare_interface();
    void declare_input(const In& in);
    void declare_output(const In& in);
    void prologue();
    void epilogue();                                                       // copies the output registers to the output variables
    Id builtin_input(uint32_t builtin, Num n, uint32_t count);             // loads a built-in variable
    Id system_input(dxbc::SystemValue v);                                  // uint
    const dxbc::SignatureElement* element(const std::vector<dxbc::SignatureElement>& sig, uint32_t reg, uint32_t mask) const;
    uint32_t input_vertices() const;

    // ---- resources.cpp
    struct Resource {
        BindingKind kind{}; uint32_t slot = 0; Dim dim = Dim::Unknown; dxbc::ReturnType ret = dxbc::ReturnType::None; uint32_t stride = 0, vec4s = 0;
        bool comparison = false, written = false, read = false, atomic = false, counter = false;
        Id var = 0, type = 0, counter_var = 0;
    };
    struct Shared { Id var = 0; uint32_t stride = 0, words = 0; };          // g#
    void declare_resources();
    void scan_uses();
    void finish_bindings();
    Resource& resource(const Operand& o);
    static Num number(dxbc::ReturnType r) { return r == dxbc::ReturnType::Uint ? Num::U : r == dxbc::ReturnType::Sint ? Num::I : Num::F; }
    Id image_type(const Resource& r, bool storage);
    Id buffer_variable(bool uniform, uint32_t vec4s, bool read_only, uint32_t binding);

    // ---- one instruction; each returns false when the opcode is not its subject
    bool alu(const In& in);
    bool alu_float(const In& in);
    bool alu_int(const In& in);
    bool sampling(const In& in);
    bool memory(const In& in);
    bool flow(const In& in);

    // sampling.cpp
    struct Shape { uint32_t coords, offsets; bool array; };
    static Shape shape(Dim d);
    Id sampled(const Resource& t, const Operand& sampler);
    void offset_operand(const In& in, const Shape& sh, uint32_t& flags, Words& args);
    void sample(const In& in);
    void gather(const In& in);
    void fetch(const In& in);
    void query(const In& in);
    void sample_position(const In& in);

    // memory.cpp
    struct Address { Id pointer_base = 0; Id word = 0; bool shared = false; };
    Address address(const Operand& target, Id byte_or_element, const Operand* byte_offset, uint32_t byte_component);
    Id word_pointer(const Address& a, uint32_t add);
    void load_words(const In& in, const Operand& target, const Address& a);
    void store_words(const Operand& target, const Address& a, const Operand& value);
    void atomic(const In& in);
    void barrier(uint32_t flags);

    // flow.cpp
    struct Block { Op kind = Op::nop; Id merge = 0, other = 0, header = 0; size_t patch = 0; Id selector = 0; std::vector<std::pair<uint32_t, Id>> cases; Id default_label = 0; bool label_fresh = false; Id current = 0; };
    Id condition(const In& in);
    void label(Id id) { live_.clear(); m_.op(spv::OpLabel, {id}); ended_ = false; }
    void branch(Id to) { if (!ended_) { flush(); m_.op(spv::OpBranch, {to}); } ended_ = true; }
    void begin_if_true(Id cond, Id& merge);
    void leave(Op kind);
    void case_label(std::optional<uint32_t> value);
    void do_return();
    void do_discard();

    const dxbc::Shader& s_;
    const TranslateOptions& o_;
    TranslatedShader& out_;
    spv::Module m_;

    std::map<uint32_t, Register> temps_, inputs_, outputs_, indexable_;
    std::map<uint32_t, Live> live_;
    Id icb_ = 0, positions_ = 0, depth_var_ = 0, coverage_var_ = 0;
    OT depth_kind_ = OT::OutputDepth;

    struct Slot { uint32_t reg, mask; Id var; Num type; };                                   // one location
    struct Special { uint32_t reg, mask; dxbc::SystemValue value; };                          // one system value inside a register
    std::vector<Slot> in_slots_, out_slots_;
    std::vector<Special> in_special_, out_special_;
    std::map<uint32_t, Id> gs_inputs_;                                                       // geometry: register -> arrayed input variable
    std::map<uint32_t, Id> builtins_;
    std::map<uint32_t, Id> out_builtins_;
    uint32_t gs_input_primitive_ = 0;

    std::map<uint32_t, Resource> cbuffers_, textures_, samplers_, uavs_;
    std::map<uint32_t, Shared> shared_;

    std::vector<Block> blocks_;
    bool ended_ = false;                                                                     // the current block has its terminator
    const In* current_ = nullptr;                                                            // the instruction being translated, for error messages
};

}  // namespace nue::d3d11x
