#include "a64/emit/writer.hpp"

namespace nue::legacy::arm::tool::a64 {

std::string Writer::shifted(bool wide, uint32_t n, uint32_t type, uint32_t amount) const {
    const std::string v = r(wide, n);
    if (!amount) return v;
    switch (type) {
        case 0: return fmt::format("({} << {})", v, amount);
        case 1: return fmt::format("({} >> {})", v, amount);
        case 2: return wide ? fmt::format("uint64_t(int64_t({}) >> {})", v, amount) : fmt::format("uint32_t(int32_t({}) >> {})", v, amount);
        default: return fmt::format("a64_ror({}, {})", v, amount);
    }
}
std::string Writer::extended(uint32_t n, uint32_t option, uint32_t shift) const {
    static constexpr const char* kCast[] = {"uint64_t(uint8_t({}))", "uint64_t(uint16_t({}))", "uint64_t(uint32_t({}))", "{}", "uint64_t(int64_t(int8_t({})))", "uint64_t(int64_t(int16_t({})))",
                                            "uint64_t(int64_t(int32_t({})))", "{}"};
    const std::string v = fmt::format(fmt::runtime(kCast[option & 7]), x(n));
    return shift ? fmt::format("({} << {})", v, shift) : v;
}
std::string Writer::condition(uint32_t cond) const {
    static constexpr const char* kText[] = {"c.z", "!c.z", "c.c", "!c.c", "c.n", "!c.n", "c.o", "!c.o", "c.c && !c.z", "!c.c || c.z", "c.n == c.o", "c.n != c.o", "!c.z && c.n == c.o",
                                            "c.z || c.n != c.o", "true", "true"};
    return kText[cond & 15];
}

void Writer::go_to(int64_t target) {
    if (function.contains(target)) { line("goto {};", label(uint32_t(target))); return; }
    uint64_t slot;
    if (stub_slot(target, slot)) { jump(fmt::format("A64_LOAD64({})", image_address(int64_t(slot)))); return; }
    const CodeFunction* const f = analysis.find(target);
    if (!f) {
        unit.note("{}: a branch to {:X}, where no function begins", function.name, uint64_t(target));
        jump(image_address(target));
    } else if (guarded) {
        tails.insert(f->offset);
        line("goto T_{:X};", f->offset);
    } else line("A64_TAIL({});", f->name);
}
void Writer::jump(const std::string& target) {
    if (guarded) {
        jumps = true;
        line("go = {};", target);
        line("goto leave;");
    } else line("A64_JUMP({});", target);
}
// adrp xN, page; ldr xM, [xN, #offset]; ... br xM. A call of it is a call through the pointer: what else the stub writes, x16 and x17, belongs to nobody across a call.
bool Writer::stub_slot(int64_t offset, uint64_t& slot) const {
    if (offset < 0 || !analysis.stubs.count(uint32_t(offset))) return false;
    const Insn page = image.instruction(uint32_t(offset)), load = image.instruction(uint32_t(offset) + 4);
    if (!page.is(A64Op::ADRP) || !load.is(A64Op::STRx_LDRx_imm_2) || load.bits(31, 22) != 0x3E5 || load.bits(9, 5) != page.bits(4, 0)) return false;
    slot = uint64_t(page.target()) + load.bits(21, 10) * 8;
    return true;
}

void Writer::unimplemented(const Insn& i) {
    unit.problem("{}: not translated: {:X} {}", function.name, i.offset, format(i));
    line("A64_STOP(Unimplemented, {}, 0x{:X}u);", image_address(i.offset), i.word);
}
void Writer::refuse(const Insn& i, std::string_view why) {
    unit.problem("{}: refused: {:X} {}: {}", function.name, i.offset, format(i), why);
    line("A64_STOP(Unimplemented, {}, 0x{:X}u);", image_address(i.offset), i.word);
}

void translate(Unit& unit) {
    const Image image(unit.program);
    const Facts facts(unit.program);
    const Analysis analysis = analyse(unit, image);
    for (const auto& [offset, function] : analysis.functions) emit(unit, image, analysis, function, &facts);
}

}  // namespace nue::legacy::arm::tool::a64
