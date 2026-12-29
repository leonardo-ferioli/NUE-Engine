// The register file. Each channel of each register is a variable of its own: a compiler sees through them, and a program that never chooses a register at run time costs nothing. One
// that does goes through a function with a switch over the registers it has. An array would be shorter, but some drivers then keep all of it in memory.
#include "shaders/spirv/translator.hpp"

namespace nue::legacy::wiiu::latte::translation {

void Translator::make_registers() {
    c_.shared = uses_.indexed;
    const Id zero = c_.u(0);
    for (Registers* all : {&registers_, &copy_registers_}) for (auto& r : *all) for (Cell& cell : r) cell = c_.cell(c_.t_u, zero);
    for (Cell& cell : address_) cell = c_.cell(c_.t_u, zero);
    for (auto& side : gradients_) for (Cell& cell : side) cell = c_.cell(c_.t_f, c_.f(0));
    for (Cell& cell : depth_export_) cell = c_.cell(c_.t_u, zero);
    active_ = c_.cell(c_.t_b, c_.truth(true));
    killed_ = c_.cell(c_.t_b, c_.truth(false));
}

Id Translator::read_register(uint32_t n, uint32_t channel) { return c_.load(registers_[n & 127][channel]); }
void Translator::write_register(uint32_t n, uint32_t channel, Id value) { c_.store(registers_[n & 127][channel], value); }

// uint read(uint n): the register, or R0 when there is none with that number.
Id Translator::reader(uint32_t channel) {
    if (reader_[channel]) return reader_[channel];
    Module& m = c_.m;
    const Id fn = m.new_id(), n = m.new_id(), type = m.type(OpTypeFunction, {c_.t_u, c_.t_u}), merge = m.new_id(), outside = m.new_id();
    Module::Words& w = m.functions;
    Module::put(w, OpFunction, {c_.t_u, fn, 0, type});
    Module::put(w, OpFunctionParameter, {c_.t_u, n});
    Module::put(w, OpLabel, {m.new_id()});
    Module::Words choice{n, outside}, bodies;
    const auto give = [&](Id label, Cell& cell) {
        const Id v = m.new_id();
        Module::put(bodies, OpLabel, {label});
        Module::put(bodies, OpLoad, {c_.t_u, v, c_.pointer(cell)});
        Module::put(bodies, OpReturnValue, {v});
    };
    for (uint32_t k = 0; k < register_limit(); ++k) {
        const Id label = m.new_id();
        choice.push_back(k); choice.push_back(label);
        give(label, registers_[k][channel]);
    }
    give(outside, registers_[0][channel]);
    Module::put(w, OpSelectionMerge, {merge, 0});
    Module::put(w, OpSwitch, choice);
    w.insert(w.end(), bodies.begin(), bodies.end());
    Module::put(w, OpLabel, {merge});
    Module::put(w, OpUnreachable, {});
    Module::put(w, OpFunctionEnd, {});
    return reader_[channel] = fn;
}

// void write(uint n, uint value): nothing happens when there is no such register.
Id Translator::writer(uint32_t channel) {
    if (writer_[channel]) return writer_[channel];
    Module& m = c_.m;
    const Id fn = m.new_id(), n = m.new_id(), value = m.new_id(), type = m.type(OpTypeFunction, {m.t_void(), c_.t_u, c_.t_u}), merge = m.new_id();
    Module::Words& w = m.functions;
    Module::put(w, OpFunction, {m.t_void(), fn, 0, type});
    Module::put(w, OpFunctionParameter, {c_.t_u, n});
    Module::put(w, OpFunctionParameter, {c_.t_u, value});
    Module::put(w, OpLabel, {m.new_id()});
    Module::Words choice{n, merge}, bodies;
    for (uint32_t k = 0; k < register_limit(); ++k) {
        const Id label = m.new_id();
        choice.push_back(k); choice.push_back(label);
        Module::put(bodies, OpLabel, {label});
        Module::put(bodies, OpStore, {c_.pointer(registers_[k][channel]), value});
        Module::put(bodies, OpBranch, {merge});
    }
    Module::put(w, OpSelectionMerge, {merge, 0});
    Module::put(w, OpSwitch, choice);
    w.insert(w.end(), bodies.begin(), bodies.end());
    Module::put(w, OpLabel, {merge});
    Module::put(w, OpReturn, {});
    Module::put(w, OpFunctionEnd, {});
    return writer_[channel] = fn;
}

Id Translator::read_indexed(uint32_t base, Id offset, uint32_t channel) {
    if (base >= kFirstTemporary) return read_register(base, channel);                  // temporaries are not indexed
    if (copying_) stop("the program that copies vertices indexes its registers");
    const Id n = c_.i_bits(c_.op_i(OpIAdd, c_.i(int32_t(base)), offset));              // below 0 it becomes a large number, for which there is no register either
    return c_.m.op_id(OpFunctionCall, c_.t_u, {reader(channel), n});
}

void Translator::write_indexed(uint32_t base, Id offset, uint32_t channel, Id value) {
    if (base >= kFirstTemporary) { write_register(base, channel, value); return; }
    if (copying_) stop("the program that copies vertices indexes its registers");
    const Id n = c_.i_bits(c_.op_i(OpIAdd, c_.i(int32_t(base)), offset));
    c_.m.op_id(OpFunctionCall, c_.m.t_void(), {writer(channel), n, value});
    for (auto& r : registers_) Code::forget(r[channel]);
}

}  // namespace nue::legacy::wiiu::latte::translation
