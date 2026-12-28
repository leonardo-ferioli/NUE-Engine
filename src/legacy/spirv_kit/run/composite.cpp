// Vectors, arrays and structs. A value is a row of words, so taking a part out or putting one in is copying words.
#include "run/machine.hpp"

#include <algorithm>

namespace nue::legacy::spirv::detail {

uint32_t Machine::part(uint32_t type, uint32_t index) const {
    const Type& t = p_.type(type);
    return t.kind == Kind::Struct ? t.starts[index] : index * p_.type(t.element).words;
}

bool Machine::composite(const Instruction& in) {
    const auto reach = [&](Id type, size_t from) {            // the numbers from operand `from` on, counted from 0
        uint32_t at = 0;
        for (size_t i = from; i < in.args.size(); ++i) {
            const Type& t = p_.type(type);
            at += part(type, in.args[i]);
            type = t.kind == Kind::Struct ? t.members[in.args[i]] : t.element;
        }
        return at;
    };
    switch (in.op) {
        case OpCompositeExtract: std::copy_n(arg(in, 1) + reach(p_.ids[in.args[0]].type, 1), width(in.type), out(in)); return true;
        case OpCompositeInsert:
            std::copy_n(arg(in, 2), width(in.type), out(in));
            std::copy_n(arg(in, 1), width(p_.ids[in.args[0]].type), out(in) + reach(in.type, 2));
            return true;
        case OpCompositeConstruct: {
            uint32_t* to = out(in);
            for (uint32_t n = 1; n <= in.args.size(); ++n) to = std::copy_n(arg(in, n), width(p_.ids[in.args[n - 1]].type), to);
            return true;
        }
        case OpVectorShuffle: {
            const uint32_t *a = arg(in, 1), *b = arg(in, 2), first = width(p_.ids[in.args[0]].type);
            uint32_t* to = out(in);
            for (size_t i = 2; i < in.args.size(); ++i) {
                const uint32_t c = in.args[i];
                to[i - 2] = c == kNone ? 0 : c < first ? a[c] : b[c - first];
            }
            return true;
        }
        case OpVectorExtractDynamic: {
            const uint32_t i = *arg(in, 2);
            const bool there = i < width(p_.ids[in.args[0]].type);
            if (!there) note(in, "component " + std::to_string(int32_t(i)));
            *out(in) = there ? arg(in, 1)[i] : 0;
            return true;
        }
        case OpVectorInsertDynamic: {
            const uint32_t i = *arg(in, 3);
            std::copy_n(arg(in, 1), width(in.type), out(in));
            if (i < width(in.type)) out(in)[i] = *arg(in, 2);
            else note(in, "component " + std::to_string(int32_t(i)));
            return true;
        }
        case OpCopyObject: std::copy_n(arg(in, 1), width(in.type), out(in)); return true;
        case OpUndef: std::fill_n(out(in), width(in.type), 0u); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
