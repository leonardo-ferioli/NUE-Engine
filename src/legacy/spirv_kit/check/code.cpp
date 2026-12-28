#include "check/code.hpp"

namespace nue::legacy::spirv::detail {

void check_code(const Program& p, const Routine& r) { CodeCheck(p, r).run(); }

void CodeCheck::run() {
    for (const Instruction& in : r_.code) {
        in_ = &in;
        // The first part that knows the instruction answers. One that none knows is left to the machine, which says so when it comes to it.
        [[maybe_unused]] const bool known = arithmetic() || comparison() || bits() || composite() || memory() || extended() || image() || control() || matrix();
    }
}

void CodeCheck::wrong_operand(uint32_t n, const std::string& wanted) const {
    wrong("operand " + std::to_string(n) + " (" + p_.show(id(n)) + ") is a " + p_.describe(p_.ids[id(n)].type) + ", not " + wanted);
}

Id CodeCheck::type_id(uint32_t n) const {
    if (n > in_->args.size()) wrong("operand " + std::to_string(n) + " is missing");
    const Id v = id(n);
    if (p_.holds_value(v)) return p_.ids[v].type;
    wrong("operand " + std::to_string(n) + " (" + p_.show(v) + ") " + (p_.is(v, What::Nothing) ? "is never defined" : "is no value"));
}

Numbers CodeCheck::result(Kind kind) const {
    const Numbers r = numbers(p_, in_->type);
    if (r.kind != kind) wrong("its result is a " + p_.describe(in_->type));
    return r;
}

void CodeCheck::exactly(uint32_t n, Id type) const { if (type_id(n) != type) wrong_operand(n, "a " + p_.describe(type)); }

void CodeCheck::numeric(uint32_t n, Kind kind, uint32_t count) const {
    const Numbers x = numbers_of(n);
    if (x.kind != kind || x.count != count)
        wrong_operand(n, (count == 1 ? "one " : std::to_string(count) + " components of ") + std::string(kind == Kind::Float ? "float" : kind == Kind::Int ? "integer" : "bool"));
}

uint32_t CodeCheck::constant_number(uint32_t n) const {
    if (!p_.is(id(n), What::Constant) || type(n).kind != Kind::Int) wrong("operand " + std::to_string(n) + " (" + p_.show(id(n)) + ") is no constant integer");
    return p_.constant_word(id(n));
}

// Calls, returns, conditions, and what only some kinds of shaders have.
bool CodeCheck::control() {
    const auto only = [&](uint32_t model, const char* kind) { if (p_.model != model) wrong(std::string("only in a ") + kind + " shader"); };
    switch (in_->op) {
        case OpFunctionCall: {
            if (!p_.is(id(1), What::Routine)) wrong(p_.show(id(1)) + " is no function");
            const Routine& callee = p_.routines[p_.ids[id(1)].routine];
            if (callee.returns != in_->type) wrong(p_.show(callee.id) + " returns a " + p_.describe(callee.returns) + ", not a " + p_.describe(in_->type));
            if (in_->args.size() - 1 != callee.parameters.size())
                wrong(p_.show(callee.id) + " takes " + std::to_string(callee.parameters.size()) + " arguments, not " + std::to_string(in_->args.size() - 1));
            for (uint32_t i = 0; i < callee.parameters.size(); ++i) exactly(i + 2, p_.ids[callee.parameters[i]].type);
            return true;
        }
        case OpReturn:
            if (p_.type(r_.returns).kind != Kind::Void) wrong(p_.show(r_.id) + " returns a " + p_.describe(r_.returns));
            return true;
        case OpReturnValue: exactly(1, r_.returns); return true;
        case OpBranchConditional:
            numeric(1, Kind::Bool, 1);
            if (in_->args.size() != 3 && in_->args.size() != 5) wrong("one weight, or more than two");
            return true;
        case OpSwitch: numeric(1, Kind::Int, 1); return true;
        case OpKill: case OpTerminateInvocation: case OpDemoteToHelperInvocation: only(kFragment, "fragment"); return true;
        case OpIsHelperInvocation: only(kFragment, "fragment"); if (result(Kind::Bool).count != 1) wrong("its result is a " + p_.describe(in_->type)); return true;
        case OpEmitVertex: case OpEndPrimitive: only(kGeometry, "geometry"); return true;
        case OpControlBarrier:
            only(kCompute, "compute");
            for (uint32_t n = 1; n <= 3; ++n) constant_number(n);
            return true;
        case OpMemoryBarrier: constant_number(1); constant_number(2); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
