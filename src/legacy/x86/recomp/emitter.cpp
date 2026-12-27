#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

const char* Emitter::type(unsigned bits) {
    switch (bits) { case 8: return "uint8_t"; case 16: return "uint16_t"; case 64: return "uint64_t"; default: return "uint32_t"; }
}
const char* Emitter::signed_type(unsigned bits) {
    switch (bits) { case 8: return "int8_t"; case 16: return "int16_t"; case 64: return "int64_t"; default: return "int32_t"; }
}

std::string Emitter::reg(ZydisRegister r) const {
    static constexpr const char* kNames[] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
    if (r >= ZYDIS_REGISTER_EAX && r <= ZYDIS_REGISTER_EDI) return fmt::format("ctx.{}.u32", kNames[r - ZYDIS_REGISTER_EAX]);
    if (r >= ZYDIS_REGISTER_AX && r <= ZYDIS_REGISTER_DI) return fmt::format("ctx.{}.u16", kNames[r - ZYDIS_REGISTER_AX]);
    if (r >= ZYDIS_REGISTER_AL && r <= ZYDIS_REGISTER_BL) return fmt::format("ctx.{}.l", kNames[r - ZYDIS_REGISTER_AL]);
    if (r >= ZYDIS_REGISTER_AH && r <= ZYDIS_REGISTER_BH) return fmt::format("ctx.{}.h", kNames[r - ZYDIS_REGISTER_AH]);
    if (r >= ZYDIS_REGISTER_ES && r <= ZYDIS_REGISTER_GS) return fmt::format("ctx.seg[{}]", unsigned(r - ZYDIS_REGISTER_ES));
    unit.problem(fmt::format("{:08X}: register {} in {}", i.address, ZydisRegisterGetString(r), unit.decoder->text(i)));
    return "ctx.spare[0]";
}

namespace {
// The two segments that begin elsewhere than at 0. lea never adds one.
std::string behind_segment(const ZydisDecodedOperand& o, const std::string& offset) {
    if (o.mem.type == ZYDIS_MEMOP_TYPE_AGEN) return offset;
    return o.mem.segment == ZYDIS_REGISTER_FS ? "ctx.fs_base + " + offset : o.mem.segment == ZYDIS_REGISTER_GS ? "ctx.gs_base + " + offset : offset;
}
}  // namespace

std::string Emitter::offset(const ZydisDecodedOperand& o) const {
    std::string s;
    const auto add = [&](const std::string& term) { if (!s.empty()) s += " + "; s += term; };
    if (o.mem.base != ZYDIS_REGISTER_NONE) add(reg(o.mem.base));
    if (o.mem.index != ZYDIS_REGISTER_NONE) add(o.mem.scale > 1 ? fmt::format("{} * {}u", reg(o.mem.index), unsigned(o.mem.scale)) : reg(o.mem.index));
    const uint32_t offset = uint32_t(o.mem.disp.value);
    if (offset || s.empty()) add(fmt::format("0x{:X}u", offset));
    return i.d.address_width == 16 ? fmt::format("uint32_t(uint16_t({}))", s) : s;
}
std::string Emitter::address(const ZydisDecodedOperand& o) const { return behind_segment(o, offset(o)); }

std::string Emitter::bit_address(const ZydisDecodedOperand& o, const std::string& index) const {
    const std::string s = fmt::format("x86_bit_address<{}>({}, {})", type(o.size), offset(o), index);
    return behind_segment(o, i.d.address_width == 16 ? fmt::format("uint32_t(uint16_t({}))", s) : s);    // an address of 16 bits goes round at 64 KiB, wherever the bit is
}

Emitter::Access Emitter::access(const ZydisDecodedOperand& o) const {
    const uint32_t high = unit.options.high;
    if (!high) return Access::Ram;
    if (is_absolute(o)) return uint32_t(o.mem.disp.value) >= high ? Access::Hardware : Access::Ram;
    if (o.mem.segment == ZYDIS_REGISTER_FS || o.mem.base == ZYDIS_REGISTER_ESP) return Access::Ram;
    if (o.mem.base == ZYDIS_REGISTER_EBP && fn.frame_pointer) return Access::Ram;
    for (const auto& [begin, end] : unit.options.no_hardware) if (i.address >= begin && i.address < end) return Access::Ram;
    return Access::Any;
}

std::string Emitter::load(const char* t, const ZydisDecodedOperand& o, const std::string& at) const {
    switch (access(o)) {
    case Access::Ram: return fmt::format("X86_RAM_LOAD({}, {})", t, at);
    case Access::Hardware: return fmt::format("X86_HW_LOAD({}, {})", t, at);
    default: return fmt::format("X86_LOAD({}, {})", t, at);
    }
}
void Emitter::store(const char* t, const ZydisDecodedOperand& o, const std::string& at, const std::string& v) {
    switch (access(o)) {
    case Access::Ram: line("X86_RAM_STORE({}, {}, {});", t, at, v); break;
    case Access::Hardware: line("X86_HW_STORE({}, {}, {});", t, at, v); break;
    default: line("X86_STORE({}, {}, {});", t, at, v); break;
    }
}

std::string Emitter::value(const ZydisDecodedOperand& o) const {
    if (is_register(o)) return reg(o.reg.value);
    if (is_memory(o)) return load(type(o.size), o, address(o));
    const unsigned bits = i.operands() > 0 && !is_immediate(i.op[0]) ? i.op[0].size : i.d.operand_width;     // a byte is sign-extended by the instruction
    const uint32_t v = uint32_t(o.imm.value.u);
    return bits == 8 ? fmt::format("uint8_t(0x{:X}u)", v & 0xFF) : bits == 16 ? fmt::format("uint16_t(0x{:X}u)", v & 0xFFFF) : fmt::format("0x{:X}u", v);
}
std::string Emitter::value_as(const char* t, const ZydisDecodedOperand& o) const { return load(t, o, address(o)); }

void Emitter::assign(const ZydisDecodedOperand& o, const std::string& v) {
    if (is_register(o)) line("{} = {};", reg(o.reg.value), v);
    else store(type(o.size), o, address(o), v);
}
void Emitter::modify(const ZydisDecodedOperand& o, const std::function<std::string(const std::string&)>& change) {
    if (is_register(o)) return line("{} = {};", reg(o.reg.value), change(reg(o.reg.value)));
    line("const uint32_t a = {};", address(o));
    store(type(o.size), o, "a", change(load(type(o.size), o, "a")));
}

std::string Emitter::call(const char* helper, unsigned bits, std::initializer_list<std::string> arguments) const {
    std::string s = fmt::format("{}<0x{:X}u, {}>(f", helper, needed(), type(bits));
    for (const std::string& a : arguments) s += ", " + a;
    return s + ")";
}
const char* Emitter::condition(unsigned code) {
    static constexpr const char* kNames[] = {"X86_CC_O", "X86_CC_NO", "X86_CC_B", "X86_CC_NB", "X86_CC_Z", "X86_CC_NZ", "X86_CC_BE", "X86_CC_NBE",
                                             "X86_CC_S", "X86_CC_NS", "X86_CC_P", "X86_CC_NP", "X86_CC_L", "X86_CC_NL", "X86_CC_LE", "X86_CC_NLE"};
    return kNames[code & 15];
}
void Emitter::save_flags() { line("x86_save_flags(ctx, f);"); }
void Emitter::load_flags() { line("x86_load_flags(ctx, f);"); }

bool Emitter::inside(uint32_t target) const { return fn.labels.contains(target); }
std::string Emitter::go(uint32_t target) const {
    if (inside(target)) return target <= i.address ? fmt::format("X86_SAFEPOINT(); goto loc_{:08X};", target) : fmt::format("goto loc_{:08X};", target);
    const Function* other = unit.function_at(target);
    if (other && !unit.options.host_functions.contains(target)) return fmt::format("x86_save_flags(ctx, f); X86_CALL({}); return;", other->name);
    return fmt::format("x86_save_flags(ctx, f); X86_CALL_ADDRESS(0x{:X}u); return;", target);
}
void Emitter::call_address(uint32_t target) {
    const Function* other = unit.function_at(target);
    if (other && !unit.options.host_functions.contains(target)) line("X86_CALL({});", other->name);
    else line("X86_CALL_ADDRESS(0x{:X}u);", target);
}

}  // namespace nue::legacy::x86::tool
