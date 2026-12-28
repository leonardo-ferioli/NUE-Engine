// Vectors, arrays and structs: made, cut and put together again.
#include "check/code.hpp"

namespace nue::legacy::spirv::detail {

Id CodeCheck::reach(uint32_t n, Id at, uint32_t from) const {
    if (from > in_->args.size()) wrong("no index");
    for (uint32_t i = from; i <= in_->args.size(); ++i) {
        const Type& t = p_.type(at);
        const uint32_t index = in_->args[i - 1];
        const uint32_t count = t.kind == Kind::Struct ? uint32_t(t.members.size()) : t.kind == Kind::Vector || t.kind == Kind::Matrix || t.kind == Kind::Array ? t.count : 0;
        if (index >= count) wrong("index " + std::to_string(index) + " into a " + p_.describe(at) + ", part of operand " + std::to_string(n));
        at = t.kind == Kind::Struct ? t.members[index] : t.element;
    }
    return at;
}

void CodeCheck::shuffle() {
    const Instruction& in = *in_;
    const Type& r = p_.type(in.type);
    if (r.kind != Kind::Vector) wrong("its result is a " + p_.describe(in.type));
    uint32_t have = 0;
    for (uint32_t n = 1; n <= 2; ++n) {
        const Type& t = type(n);
        if (t.kind != Kind::Vector || t.element != r.element) wrong_operand(n, "a vector of " + p_.describe(r.element));
        have += t.count;
    }
    if (in.args.size() - 2 != r.count) wrong(std::to_string(in.args.size() - 2) + " components for a " + p_.describe(in.type));
    for (size_t i = 2; i < in.args.size(); ++i)
        if (in.args[i] >= have && in.args[i] != kNone) wrong("component " + std::to_string(in.args[i]) + " of two vectors that have " + std::to_string(have));
}

void CodeCheck::construct() {
    const Instruction& in = *in_;
    const Type& r = p_.type(in.type);
    const uint32_t given = uint32_t(in.args.size());
    if (r.kind == Kind::Vector) {                              // of scalars and vectors, in any mixture
        uint32_t have = 0;
        for (uint32_t n = 1; n <= given; ++n) {
            const Type& t = type(n);
            if (type_id(n) != r.element && !(t.kind == Kind::Vector && t.element == r.element)) wrong_operand(n, "a " + p_.describe(r.element) + " or a vector of them");
            have += t.words;
        }
        if (have != r.count) wrong(std::to_string(have) + " components for a " + p_.describe(in.type));
        if (given < 2) wrong("one part: a vector is made of two or more");
        return;
    }
    if (r.kind != Kind::Matrix && r.kind != Kind::Array && r.kind != Kind::Struct) wrong("its result is a " + p_.describe(in.type));
    const size_t wanted = r.kind == Kind::Struct ? r.members.size() : r.count;
    if (given != wanted) wrong(std::to_string(given) + " parts for a " + p_.describe(in.type));
    for (uint32_t n = 1; n <= given; ++n) exactly(n, r.kind == Kind::Struct ? r.members[n - 1] : r.element);
}

bool CodeCheck::composite() {
    const Instruction& in = *in_;
    switch (in.op) {
        case OpVectorExtractDynamic:
            if (type(1).kind != Kind::Vector) wrong_operand(1, "a vector");
            if (type(1).element != in.type) wrong("its result is a " + p_.describe(in.type));
            numeric(2, Kind::Int, 1);
            return true;
        case OpVectorInsertDynamic:
            if (p_.type(in.type).kind != Kind::Vector) wrong("its result is a " + p_.describe(in.type));
            exactly(1, in.type); exactly(2, p_.type(in.type).element); numeric(3, Kind::Int, 1);
            return true;
        case OpVectorShuffle: shuffle(); return true;
        case OpCompositeConstruct: construct(); return true;
        case OpCompositeExtract:
            if (const Id found = reach(1, type_id(1), 2); found != in.type) wrong("its result is a " + p_.describe(in.type) + ", and there is a " + p_.describe(found));
            return true;
        case OpCompositeInsert: exactly(2, in.type); exactly(1, reach(2, in.type, 3)); return true;
        case OpCopyObject:
            exactly(1, in.type);
            if (const Variable* v = p_.variable(id(1)); read_only_.contains(id(1)) || (v && v->read_only)) read_only_.insert(in.result);
            return true;
        case OpUndef:
            if (const Type& t = p_.type(in.type); t.kind == Kind::Void || t.kind == Kind::Pointer || t.kind == Kind::Function || t.opaque || t.endless) wrong("its result is a " + p_.describe(in.type));
            return true;
        case OpPhi:
            if (const Type& t = p_.type(in.type); t.kind == Kind::Void || t.kind == Kind::Pointer || t.opaque) wrong("a " + p_.describe(in.type) + ", which cannot depend on the way that was taken");
            for (uint32_t n = 1; n <= in.args.size(); n += 2) exactly(n, in.type);
            return true;
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
