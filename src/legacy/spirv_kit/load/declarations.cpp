// What stands in front of the types: capabilities, the entry point, names, decorations.
#include "load/reader.hpp"

namespace nue::legacy::spirv::detail {

bool Reader::declaration(const Instruction& in) {
    switch (in.op) {
        case OpCapability: p_.capabilities.insert(in.args[0]); return true;
        case OpExtension: p_.extensions.insert(isa::read_text(in.args)); return true;
        case OpExtInstImport: {
            const std::string set = isa::read_text(in.args);
            define(in, in.result, What::Import);
            if (set == "GLSL.std.450") p_.glsl = in.result;
            else if (!set.starts_with("NonSemantic.")) refuse(in, "\"" + set + "\" is not known to the evaluator");
            return true;
        }
        case OpMemoryModel:
            if (in.args[0] != 0) refuse(in, "the addressing model is not Logical");
            if (in.args[1] != 1 && in.args[1] != 3) refuse(in, "the memory model is neither GLSL450 nor Vulkan");
            return true;
        case OpEntryPoint: entry_point(in); return true;
        case OpExecutionMode:
            if (in.args[0] == p_.entry_id) p_.modes[in.args[1]].assign(in.args.begin() + 2, in.args.end());
            return true;
        case OpString: define(in, in.result, What::Text); return true;
        case 2: case OpSource: case 4: case 330: return true;         // OpSourceContinued, OpSourceExtension, OpModuleProcessed
        case OpName: p_.names[in.args[0]] = isa::read_text(in.args.subspan(1)); return true;
        case OpMemberName: return true;
        case OpDecorate: decorate(in, p_.decorations[in.args[0]], in.args.subspan(1)); return true;
        case OpMemberDecorate: decorate(in, p_.member_decorations[{in.args[0], in.args[1]}], in.args.subspan(2)); return true;
        case 73: case 74: case 75: case 332: case 331: refuse(in, "is not known to the evaluator");    // groups of decorations, modes and decorations that take ids
        default: return false;
    }
}

// The first entry point is the one that runs. A module with several is read as far as that one needs it.
void Reader::entry_point(const Instruction& in) {
    if (p_.entry_id) return;
    p_.model = in.args[0];
    p_.entry_id = in.args[1];
    p_.entry_at = in.at;
    for (const isa::Piece& piece : pieces_)
        if (piece.kind == 'i' && piece.at > 2) p_.interface.push_back(p_.words[in.at + piece.at]);
}

void Reader::decorate(const Instruction& in, Decorations& d, std::span<const uint32_t> words) {
    const auto number = [&](uint32_t& to) {
        if (words.size() != 2) refuse(in, std::string(isa::name_of('D', words[0])) + " takes one number");
        to = words[1];
    };
    switch (words[0]) {
        case DecBlock: d.block = true; break;
        case DecBufferBlock: d.buffer_block = true; break;
        case DecRowMajor: d.row_major = true; break;
        case DecColMajor: d.col_major = true; break;
        case DecFlat: d.flat = true; break;
        case DecNonWritable: d.non_writable = true; break;
        case DecNonReadable: d.non_readable = true; break;
        case DecArrayStride: number(d.array_stride); break;
        case DecMatrixStride: number(d.matrix_stride); break;
        case DecBuiltIn: number(d.builtin); break;
        case DecLocation: number(d.location); break;
        case DecComponent: number(d.component); break;
        case DecIndex: number(d.index); break;
        case DecBinding: number(d.binding); break;
        case DecDescriptorSet: number(d.set); break;
        case DecOffset: number(d.offset); break;
        default: break;                                               // says nothing about results: interpolation, precision, hints
    }
}

}  // namespace nue::legacy::spirv::detail
