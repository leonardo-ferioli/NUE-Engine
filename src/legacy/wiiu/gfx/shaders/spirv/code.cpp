// Variables and blocks of the translated program.
#include "shaders/spirv/code.hpp"

#include <cstdarg>
#include <cstdio>

namespace nue::legacy::wiiu::latte::translation {

void stop(const char* format, ...) {
    char line[256];
    va_list a;
    va_start(a, format);
    std::vsnprintf(line, sizeof line, format, a);
    va_end(a);
    throw Unsupported{line};
}

Code::Code() { t_u = m.t_uint(); t_f = m.t_float(); t_i = m.t_int(); t_b = m.t_bool(); m.capability(CapShader); }

Id Code::pointer(Cell& c) {
    if (!c.variable) c.variable = shared ? m.global(Private, c.type, c.initial) : m.local(c.type, c.initial);
    return c.variable;
}
Id Code::load(Cell& c) {
    if (c.value && c.block == block_) return c.value;
    c.value = m.op_id(OpLoad, c.type, {pointer(c)});
    c.block = block_;
    return c.value;
}
void Code::store(Cell& c, Id v) {
    m.op(OpStore, {pointer(c), v});
    c.value = v;
    c.block = block_;
}

void Code::label(Id id) {
    if (open_) m.op(OpBranch, {id});
    m.op(OpLabel, {id});
    ++block_;
    open_ = true;
}
void Code::branch(Id to) {
    if (open_) m.op(OpBranch, {to});
    open_ = false;
}
void Code::branch_if(Id condition, Id yes, Id no, Id merge) {
    m.op(OpSelectionMerge, {merge, 0});
    m.op(OpBranchConditional, {condition, yes, no});
    open_ = false;
}
void Code::leave_if(Id condition, Id to) {
    const Id next = new_label();
    branch_if(condition, to, next, next);
    label(next);
}
Code::If Code::begin_if(Id condition, bool two_ways) {
    const Id yes = new_label();
    If at;
    at.merge = new_label();
    at.other = two_ways ? new_label() : at.merge;
    branch_if(condition, yes, at.other, at.merge);
    label(yes);
    return at;
}
void Code::begin_else(const If& at) {
    branch(at.merge);
    label(at.other);
}
void Code::end_if(const If& at) {
    branch(at.merge);
    label(at.merge);
}
void Code::end_program() {
    m.op(OpReturn, {});
    open_ = false;
}
void Code::kill_pixel() {
    m.op(OpKill, {});
    open_ = false;
}

}  // namespace nue::legacy::wiiu::latte::translation
