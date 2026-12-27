// Every encoding of 0F xx with its prefixes, through the decoder and the emitter: what belongs to MMX or SSE is translated, all 106 instructions of them, and what
// belongs to a later set is refused by its name.
#include "legacy/x86/asm.hpp"
#include "nue_test.h"
#include "recomp/emitter.hpp"

#include <set>

using namespace x86_test;
using namespace nue::legacy::x86::tool;

namespace {

struct Answer { std::string problem, text; };
Answer translated(const std::vector<uint8_t>& bytes) {
    Asm a(0x1000);
    a.out = bytes;
    a.ret();
    Unit u;
    u.program.name = "t";
    u.program.entry = 0x1000;
    u.program.sections.push_back({".text", a.base, uint32_t(a.out.size()), true, false, a.out});
    u.options.high = 0xF0000000;
    u.decoder = std::make_unique<Decoder>(u.program);
    find_functions(u);
    Answer out;
    out.text = translate(u, u.functions.at(0x1000));
    for (const std::string& p : u.problems) out.problem += p + "\n";
    return out;
}

bool is_mine(ZydisISASet set) {
    return set == ZYDIS_ISA_SET_PENTIUMMMX || set == ZYDIS_ISA_SET_SSE || set == ZYDIS_ISA_SET_SSEMXCSR || set == ZYDIS_ISA_SET_SSE_PREFETCH;
}
bool is_later(ZydisISASet set) {
    return set == ZYDIS_ISA_SET_SSE2 || set == ZYDIS_ISA_SET_SSE2MMX || set == ZYDIS_ISA_SET_SSE3 || set == ZYDIS_ISA_SET_SSSE3 || set == ZYDIS_ISA_SET_SSSE3MMX || set == ZYDIS_ISA_SET_SSE4 || set == ZYDIS_ISA_SET_SSE42;
}

TEST_CASE(every_encoding) {
    ZydisDecoder decoder;
    ZydisDecoderInit(&decoder, ZYDIS_MACHINE_MODE_LEGACY_32, ZYDIS_STACK_WIDTH_32);
    std::set<ZydisMnemonic> mine, later;
    int count = 0;
    for (const int prefix : {0, 0xF3, 0xF2, 0x66}) {
        for (int opcode = 0; opcode < 256; ++opcode) {
            for (int modrm = 0; modrm < 256; ++modrm) {
                if ((modrm & 7) > 1) continue;                                               // every digit and register in the middle; two of the eight at the end are enough
                std::vector<uint8_t> bytes;
                if (prefix) bytes.push_back(uint8_t(prefix));
                for (const int b : {0x0F, opcode, modrm, 0x05, 0x01, 0x00, 0x00, 0x00}) bytes.push_back(uint8_t(b));       // distances and immediates
                ZydisDecodedInstruction d;
                ZydisDecodedOperand operands[ZYDIS_MAX_OPERAND_COUNT];
                if (ZYAN_FAILED(ZydisDecoderDecodeFull(&decoder, bytes.data(), bytes.size(), &d, operands))) continue;
                const ZydisISASet set = d.meta.isa_set;
                if (!is_mine(set) && !is_later(set)) continue;
                bytes.resize(d.length);
                const Answer a = translated(bytes);
                const bool good = is_mine(set) ? a.problem.empty() && a.text.find("X86_TRAP") == std::string::npos
                                               : a.problem.find(std::string("(an instruction of ") + ZydisISASetGetString(set)) != std::string::npos;
                if (!good) {
                    std::printf("  %s:", ZydisMnemonicGetString(d.mnemonic));
                    for (const uint8_t b : bytes) std::printf(" %02X", b);
                    std::printf(" %s\n", a.problem.c_str());
                }
                CHECK(good);
                (is_mine(set) ? mine : later).insert(d.mnemonic);
                ++count;
            }
        }
    }
    std::printf("  %d encodings, %d instructions; of later sets %d\n", count, int(mine.size()), int(later.size()));
    // 60 of MMX with emms, 46 of SSE with sfence, ldmxcsr and stmxcsr, four prefetches.
    CHECK_EQ(mine.size(), size_t(112));
    CHECK(later.size() > 60);
}

TEST_CASE(forms) {
    const auto has = [](std::initializer_list<int> bytes, const char* what) {
        std::vector<uint8_t> v;
        for (const int b : bytes) v.push_back(uint8_t(b));
        const Answer a = translated(v);
        const bool good = a.problem.empty() && a.text.find(what) != std::string::npos;
        if (!good) std::printf("%s%s", a.problem.c_str(), a.text.c_str());
        return good;
    };
    CHECK(has({0x0F, 0x58, 0xD1}, "ctx.xmm[2] = sse_addps(ctx.xmm[2], ctx.xmm[1]);"));
    CHECK(has({0x0F, 0xEF, 0x42, 0x08}, "ctx.st[0].mm = mmx_pxor(ctx.st[0].mm, X86_LOAD(uint64_t, ctx.edx.u32 + 0x8u));"));
    CHECK(has({0x0F, 0x10, 0x05, 0x00, 0x00, 0x00, 0xFD}, "ctx.xmm[0] = X86_HW_LOAD(X86Xmm, 0xFD000000u);"));
    CHECK(has({0x64, 0x0F, 0xF7, 0xD1}, "mmx_maskmovq(ctx, base, ctx.fs_base + ctx.edi.u32, ctx.st[2].mm, ctx.st[1].mm);"));
    CHECK(has({0x0F, 0x72, 0xE7, 0x1F}, "ctx.st[7].mm = mmx_psrad(ctx.st[7].mm, 31u);"));
    CHECK(has({0x0F, 0x77}, "x87_emms(ctx);"));
    CHECK(has({0x0F, 0x2A, 0xC1}, "mmx_use(ctx);"));
    CHECK(translated({0x0F, 0x2A, 0x01}).text.find("mmx_use") == std::string::npos);          // cvtpi2ps from memory
}

// The processor has eight predicates. A ninth is data, or code for another processor.
TEST_CASE(predicates) {
    CHECK(translated({0x0F, 0xC2, 0xC1, 0x07}).problem.empty());
    CHECK(translated({0x0F, 0xC2, 0xC1, 0x08}).problem.find("not translated: cmp") != std::string::npos);
    CHECK(translated({0xF3, 0x0F, 0xC2, 0xC1, 0x11}).problem.find("not translated: cmp") != std::string::npos);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(every_encoding);
RUN(forms);
RUN(predicates);
TEST_MAIN_END
