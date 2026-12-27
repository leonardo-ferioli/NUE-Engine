// Where a function may begin and what may be code. The list of ends is `Analysis::PlausibleEntry`, and the walk that a bad byte refuses `Analysis::Walk`, of
// XboxXBERecomp (see passes.hpp), adapted; that texts have to be told apart, from the notes of XboxRecomp2 on what such a search finds in a real game.
#include "analyse/guess.hpp"

namespace nue::legacy::x86::tool {
namespace {
// Of the console's processor. The emitter has the same list (recomp/emit_system.cpp), where it names what it refuses.
bool of_a_pentium_3(ZydisISASet set) {
    switch (set) {
    case ZYDIS_ISA_SET_I86: case ZYDIS_ISA_SET_I186: case ZYDIS_ISA_SET_I286REAL: case ZYDIS_ISA_SET_I286PROTECTED: case ZYDIS_ISA_SET_I386: case ZYDIS_ISA_SET_I486:
    case ZYDIS_ISA_SET_I486REAL: case ZYDIS_ISA_SET_PENTIUMREAL: case ZYDIS_ISA_SET_PENTIUMMMX: case ZYDIS_ISA_SET_PPRO: case ZYDIS_ISA_SET_FAT_NOP: case ZYDIS_ISA_SET_LAHF:
    case ZYDIS_ISA_SET_PAUSE: case ZYDIS_ISA_SET_RDPMC: case ZYDIS_ISA_SET_CMOV: case ZYDIS_ISA_SET_FCMOV: case ZYDIS_ISA_SET_FCOMI: case ZYDIS_ISA_SET_X87:
    case ZYDIS_ISA_SET_FXSAVE: case ZYDIS_ISA_SET_SSE: case ZYDIS_ISA_SET_SSEMXCSR: case ZYDIS_ISA_SET_SSE_PREFETCH:
        return true;
    default: return false;
    }
}

// One byte in four of anything decodes to something: these are what random bytes give and compilers do not.
bool is_unusual(const Insn& i) {
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_AAA: case ZYDIS_MNEMONIC_AAD: case ZYDIS_MNEMONIC_AAM: case ZYDIS_MNEMONIC_AAS: case ZYDIS_MNEMONIC_DAA: case ZYDIS_MNEMONIC_DAS: case ZYDIS_MNEMONIC_ARPL:
    case ZYDIS_MNEMONIC_BOUND: case ZYDIS_MNEMONIC_INTO: case ZYDIS_MNEMONIC_INT1: case ZYDIS_MNEMONIC_LDS: case ZYDIS_MNEMONIC_LES: case ZYDIS_MNEMONIC_SALC: case ZYDIS_MNEMONIC_HLT:
        return true;
    default: break;
    }
    if (i.d.meta.category == ZYDIS_CATEGORY_IO || i.d.meta.category == ZYDIS_CATEGORY_IOSTRINGOP || i.d.address_width == 16) return true;
    for (unsigned n = 0; n < i.operands(); ++n) {
        if (is_register(i.op[n]) && i.op[n].reg.value >= ZYDIS_REGISTER_ES && i.op[n].reg.value <= ZYDIS_REGISTER_GS) return true;
        if (is_memory(i.op[n]) && i.op[n].mem.segment == ZYDIS_REGISTER_GS) return true;
    }
    return false;
}

// What assemblers fill space with where int3 is not wanted: nop up to nine bytes long and more with prefixes, mov edi, edi, lea esi, [esi + 0].
bool does_nothing(const Insn& i) {
    if (!i.valid) return false;
    const ZydisDecodedOperand &to = i.op[0], &from = i.op[1];
    if (i.mnemonic() == ZYDIS_MNEMONIC_MOV) return is_register(to) && is_register(from) && to.size == 32 && to.reg.value == from.reg.value;
    if (i.mnemonic() == ZYDIS_MNEMONIC_LEA) return to.size == 32 && from.mem.base == to.reg.value && from.mem.index == ZYDIS_REGISTER_NONE && from.mem.disp.value == 0;
    return i.mnemonic() == ZYDIS_MNEMONIC_NOP;
}

bool can_be(const Discovery& found, const Insn& i, bool strict) {
    if (!i.valid || !of_a_pentium_3(i.d.meta.isa_set) || i.d.meta.branch_type == ZYDIS_BRANCH_TYPE_FAR) return false;
    const std::span<const uint8_t> b = found.unit.program.bytes(i.address, 2);
    if (b.size() == 2 && b[0] == 0 && b[1] == 0) return false;                      // add [eax], al: zeros
    if (strict && is_unusual(i)) return false;
    const auto data = found.read.lower_bound(i.address);
    return data == found.read.end() || *data >= i.end();                            // something reads these bytes as data
}
}  // namespace

bool reads_as_text(const Program& program, uint32_t address) {
    const std::span<const uint8_t> b = program.bytes(address, 8);
    for (const uint8_t c : b) if ((c < 0x20 || c > 0x7E) && c != '\t' && c != '\n' && c != '\r') return false;
    return !b.empty();
}

bool follows_an_end(const Discovery& found, uint32_t address) {
    const Program& program = found.unit.program;
    const Section* const s = program.find(address);
    if (!s || !s->execute) return false;
    if (s->address == address) return true;
    const Discovery::Cover last = found.at(address - 1);
    if (last == Discovery::Data) return true;
    if (last != Discovery::Unknown) {                                               // the instruction that ends here
        for (uint32_t n = 1; n <= ZYDIS_MAX_INSTRUCTION_LENGTH && n <= address - s->address; ++n) {
            if (found.at(address - n) != Discovery::Begin) continue;
            const Insn i = found.unit.decoder->at(address - n);
            if (!i.valid || i.d.length != n) continue;
            const Flow f = found.unit.flow(i);
            return f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Return || f.kind == Flow::Stop || !f.next;
        }
        return false;
    }
    // Nobody read what stands before: its last bytes have to say it.
    const auto byte = [&](uint32_t back) { const std::span<const uint8_t> b = program.bytes(address - back, 1); return back <= address - s->address && !b.empty() ? int(b[0]) : -1; };
    const auto word = [&](uint32_t back) { return uint32_t(byte(back)) | uint32_t(byte(back - 1)) << 8 | uint32_t(byte(back - 2)) << 16 | uint32_t(byte(back - 3)) << 24; };
    if (byte(1) == 0xCC || byte(1) == 0x90 || byte(1) == 0xC3) return true;
    if (byte(3) == 0xC2 && byte(1) == 0) return true;                               // ret n
    if (byte(5) == 0xE9 && found.is_code(address + word(4))) return true;           // jmp
    if (byte(2) == 0xEB && found.is_code(address + uint32_t(int32_t(int8_t(byte(1)))))) return true;
    if (byte(6) == 0xFF && byte(5) == 0x25 && found.unit.imports.contains(word(4))) return true;       // jmp [import]
    if (byte(2) == 0xFF && (byte(1) & 0xF8) == 0xE0) return true;                   // jmp r
    // Space that was filled with instructions: what stands before the filling decides. The end of a long nop is a shorter one, so each length is tried.
    for (uint32_t n = 2; n <= ZYDIS_MAX_INSTRUCTION_LENGTH && n <= address - s->address; ++n) {
        if (found.at(address - n) != Discovery::Unknown) break;
        const Insn i = found.unit.decoder->at(address - n);
        if (does_nothing(i) && i.d.length == n && follows_an_end(found, address - n)) return true;
    }
    return false;
}

bool begins_a_function(const Discovery& found, uint32_t address) {
    if (const auto s = found.starts.find(address); s != found.starts.end() && is_strong(s->second)) return true;
    if (!follows_an_end(found, address)) return false;
    const std::span<const uint8_t> last = found.unit.program.bytes(address - 1, 1);
    return address % 16 == 0 || (found.at(address - 1) == Discovery::Unknown && !last.empty() && last[0] == 0xCC);
}

bool reads_as_code(const Discovery& found, uint32_t start, bool strict) {
    const Unit& unit = found.unit;
    struct Place { uint32_t address; bool called; };                                // called: behind a call that perhaps does not come back. What stands there may be anything
    enum : uint8_t { kFirst = 1, kRest = 2 };
    std::unordered_map<uint32_t, uint8_t> mine;                                     // bytes of the instructions on these paths
    std::vector<Place> places{{start, false}};
    size_t count = 0;
    while (!places.empty()) {
        auto [address, called] = places.back();
        places.pop_back();
        for (;;) {
            const auto own = mine.find(address);
            if ((own != mine.end() && own->second == kFirst) || found.at(address) == Discovery::Begin || unit.options.host_functions.contains(address)) break;
            Insn i;
            bool good = own == mine.end() && found.is_code(address);
            if (good) {
                i = unit.decoder->at(address);
                good = can_be(found, i, strict);
                for (uint32_t n = 1; good && n < i.d.length; ++n) good = found.at(address + n) == Discovery::Unknown && !mine.contains(address + n);
            }
            if (good && address == start && i.mnemonic() == ZYDIS_MNEMONIC_INT3) good = false;
            if (!good) {
                if (called) break;
                return false;
            }
            if (++count > 4096) return true;
            for (uint32_t n = 0; n < i.d.length; ++n) mine[address + n] = n ? kRest : kFirst;
            const Flow f = unit.flow(i);
            if (f.kind == Flow::Call && !unit.options.host_functions.contains(f.target)) {
                if (!found.is_code(f.target)) return false;
                const auto known = mine.find(f.target);
                if (strict && !found.starts.contains(f.target) && !(known != mine.end() && known->second == kFirst) && !follows_an_end(found, f.target)) return false;
            }
            if (f.kind == Flow::Jump || f.kind == Flow::Branch) places.push_back({f.target, false});
            if (f.kind == Flow::Jump || f.kind == Flow::IndirectJump || f.kind == Flow::Return || f.kind == Flow::Stop || !f.next) break;
            called = f.kind == Flow::Call || f.kind == Flow::IndirectCall;
            address = f.next;
        }
    }
    return true;
}

}  // namespace nue::legacy::x86::tool
