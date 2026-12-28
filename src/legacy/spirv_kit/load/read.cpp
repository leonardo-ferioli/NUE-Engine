// The header, the cutting into instructions, their order, and the ids they name.
#include "load/reader.hpp"

namespace nue::legacy::spirv::detail {
namespace {

constexpr uint32_t kMagic = 0x07230203, kLargestBound = 4194304;      // of the specification's universal limits

// The part of a module that an instruction belongs to (2.4 of the specification); kNone: it may stand anywhere among those of its kind.
uint32_t section_of(uint32_t op) {
    switch (op) {
        case OpCapability: return 0;
        case OpExtension: return 1;
        case OpExtInstImport: return 2;
        case OpMemoryModel: return 3;
        case OpEntryPoint: return 4;
        case OpExecutionMode: case 331: return 5;                     // OpExecutionModeId
        case OpString: case OpSource: case 2: case 4: return 6;       // OpSourceContinued, OpSourceExtension
        case OpName: case OpMemberName: return 7;
        case 330: return 8;                                           // OpModuleProcessed
        case OpDecorate: case OpMemberDecorate: case 73: case 74: case 75: case 332: return 9;
        case OpNop: return kNone;
        default: return op >= OpTypeVoid && op <= 52 ? 10 : 11;         // to OpSpecConstantOp
    }
}
constexpr uint32_t kTypes = 10, kFunctions = 11;

}  // namespace

bool stands_in_front(uint32_t op) { return section_of(op) < kFunctions; }

std::unique_ptr<Program> read(std::span<const uint32_t> words) {
    auto program = std::make_unique<Program>();
    program->words.assign(words.begin(), words.end());
    Reader(*program).read();
    return program;
}

void Reader::header() {
    const auto& w = p_.words;
    if (w.size() < 5) fail(0, "a module has a header of five words, this one has " + std::to_string(w.size()));
    if (w[0] == 0x03022307) fail(0, "the words are in the other byte order");
    if (w[0] != kMagic) fail(0, "no SPIR-V: the first word is not 0x07230203");
    p_.version = w[1];
    if ((w[1] & 0xff0000ff) || w[1] >> 16 != 1 || (w[1] >> 8 & 0xff) > 6) fail(1, "no version between 1.0 and 1.6");
    if (w[3] == 0 || w[3] > kLargestBound) fail(3, "the bound of the ids is " + std::to_string(w[3]));
    if (w[4] != 0) fail(4, "the schema is not 0");
    p_.ids.resize(w[3]);
}

void Reader::read() {
    header();
    const auto& w = p_.words;
    for (uint32_t at = 5; at < w.size();) {
        const uint32_t count = w[at] >> 16;
        if (!count) fail(at, isa::op_name(w[at] & 0xffff) + " with no words");
        if (count > w.size() - at) fail(at, isa::op_name(w[at] & 0xffff) + " goes beyond the end of the module");
        instruction(at, count);
        at += count;
    }
    if (routine_) fail(uint32_t(w.size()), "the module ends inside function " + p_.show(routine_->id));
    if (section_ < 3) fail(uint32_t(w.size()), "a module without OpMemoryModel");
    if (!p_.entry_id) fail(uint32_t(w.size()), "a module without an entry point");
    if (!p_.is(p_.entry_id, What::Routine)) fail(p_.entry_at, "the entry point " + p_.show(p_.entry_id) + " is no function");
    p_.entry = p_.ids[p_.entry_id].routine;
}

void Reader::instruction(uint32_t at, uint32_t count) {
    const std::span<const uint32_t> all(p_.words.data() + at, count);
    Instruction in;
    in.at = at;
    in.op = all[0] & 0xffff;
    if (const std::string trouble = isa::cut(all, pieces_); !trouble.empty()) fail(in, trouble);
    uint32_t used = 1;
    if (used < count && !pieces_.empty() && pieces_[0].kind == 'T') in.type = all[used++];
    if (used < count && pieces_.size() >= used && pieces_[used - 1].kind == 'R') in.result = all[used++];
    in.args = all.subspan(used);
    if (in.op == OpNop || in.op == OpLine || in.op == OpNoLine) return;
    check_ids(in);
    if (routine_) { in_function(in); return; }
    check_order(in);
    if (in.op == OpFunction) { function(in); return; }
    if (declaration(in) || type(in) || constant(in)) return;
    if (in.op == OpVariable) { global_variable(in); return; }
    refuse(in, "is not known to the evaluator");
}

// Every id is below the bound, and one that an instruction of the module's head names exists already, but for those that point ahead by their nature: entry points,
// names and decorations. Inside functions the order is a matter of blocks: check/flow.cpp.
void Reader::check_ids(const Instruction& in) {
    for (const isa::Piece& piece : pieces_) {
        if (piece.kind != 'i' && piece.kind != 'T' && piece.kind != 'R') continue;
        const Id id = p_.words[in.at + piece.at];
        if (!id || id >= p_.ids.size()) fail(in, "id " + std::to_string(id) + " is not below the bound, " + std::to_string(p_.ids.size()));
        if (piece.kind == 'T' && !p_.is(id, What::Type)) fail(in, "its result type is " + p_.show(id) + ", which is no type" + (p_.ids[id].what == What::Nothing ? " yet" : ""));
        if (piece.kind == 'i' && !routine_ && section_of(in.op) >= kTypes && p_.ids[id].what == What::Nothing) fail(in, p_.show(id) + " is used before it is defined");
    }
}

void Reader::check_order(const Instruction& in) {
    uint32_t section = section_of(in.op);
    if (in.op == OpVariable || in.op == OpUndef) section = kTypes;
    if (section == kNone) return;
    if (section < section_) fail(in, "stands too late in the module");
    if (section >= kFunctions && in.op != OpFunction) fail(in, "outside a function");
    if (section > 3 && section_ < 3) fail(in, "stands before OpMemoryModel");
    if (section == 3 && section_ == 3) fail(in, "a second one");
    section_ = section;
}

IdInfo& Reader::define(const Instruction& in, Id id, What what) {
    IdInfo& info = p_.ids[id];
    if (info.what != What::Nothing) fail(in, p_.show(id) + " exists already, from word " + std::to_string(info.at));
    info.what = what;
    info.at = in.at;
    return info;
}

}  // namespace nue::legacy::spirv::detail
