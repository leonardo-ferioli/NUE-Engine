// The words of a vertex program, field by field: against the decoder of third_party/nv2a_vsh_cpu, on instructions that assemblers have written and on words at random.
#include "test_vertex_words.hpp"

using namespace xbox_test;
namespace vtx = nue::legacy::xbox::gfx::vtx;

// Its opcodes are in one list: the MAC's in the order of their numbers, then the ILU's from RCP on.
static int number(vtx::Mac op) { return int(op); }
static int number(vtx::Ilu op) { return op == vtx::Ilu::Nop ? int(NV2AOP_NOP) : op == vtx::Ilu::Mov ? int(NV2AOP_MOV) : int(NV2AOP_RCP) + int(op) - int(vtx::Ilu::Rcp); }

static uint32_t chip_mask(uint8_t mask) { return (mask & 1u) << 3 | (mask & 2u) << 1 | (mask & 4u) >> 1 | (mask & 8u) >> 3; }

static bool same(const vtx::Operand& mine, bool relative, const Nv2aVshInput& its, bool one_component) {
    const Nv2aVshRegisterType type = mine.from == vtx::From::Nothing ? NV2ART_NONE : mine.from == vtx::From::Temporary ? NV2ART_TEMPORARY : mine.from == vtx::From::Input ? NV2ART_INPUT : NV2ART_CONTEXT;
    if (type != its.type) return false;
    if (type == NV2ART_NONE) return true;
    if (mine.index != its.index || mine.negated != its.is_negated || (type == NV2ART_CONTEXT && relative != its.is_relative)) return false;
    for (unsigned n = 0; n < 4; ++n) if (mine.swizzle[one_component ? 0 : n] != its.swizzle[n]) return false;
    return true;
}
static bool same_writes(const Nv2aVshOperation& op, uint8_t temporary, uint8_t mask, bool third, const vtx::Instruction& i) {
    unsigned at = 0;
    if (mask) {
        const Nv2aVshOutput& o = op.outputs[at++];
        if (o.type != NV2ART_TEMPORARY || o.index != temporary || uint32_t(o.writemask) != chip_mask(mask)) return false;
    }
    if (third && i.output_mask) {
        const Nv2aVshOutput& o = op.outputs[at++];
        if (o.type != (i.to_constant ? NV2ART_CONTEXT : NV2ART_OUTPUT) || (i.to_constant ? o.index : o.index & 15) != i.output || uint32_t(o.writemask) != chip_mask(i.output_mask)) return false;
    }
    return at == 2 || op.outputs[at].type == NV2ART_NONE;
}

// False: the other decoder does not take the words. `equal` says whether both read the same in them.
static bool compare(const std::array<uint32_t, 4>& words, bool& equal) {
    Nv2aVshStep step{};
    if ((words[1] >> 21 & 15) > uint32_t(vtx::Mac::Arl)) return false;                               // it looks them up beyond the end of its table
    if (nv2a_vsh_parse_step(&step, words.data()) != NV2AVPR_SUCCESS) return false;
    const vtx::Instruction i = vtx::decode(words[1], words[2], words[3]);
    equal = number(i.mac) == int(step.mac.opcode) && number(i.ilu) == int(step.ilu.opcode) && i.last == step.is_final;
    if (!equal || (i.mac == vtx::Mac::Nop && i.ilu == vtx::Ilu::Nop)) return true;
    if (i.reads_a()) {
        equal = equal && same(i.a, i.relative, step.mac.inputs[0], false);
        if (i.reads_b()) equal = equal && same(i.b, i.relative, step.mac.inputs[1], false);
        if (i.mac == vtx::Mac::Add) equal = equal && same(i.c, i.relative, step.mac.inputs[1], false);
        if (i.mac == vtx::Mac::Mad) equal = equal && same(i.c, i.relative, step.mac.inputs[2], false);
        if (i.mac != vtx::Mac::Arl) equal = equal && same_writes(step.mac, i.mac_temporary, i.mac_mask, !i.output_from_ilu, i);
    }
    if (i.ilu != vtx::Ilu::Nop) {
        equal = equal && same(i.c, i.relative, step.ilu.inputs[0], i.ilu != vtx::Ilu::Mov && i.ilu != vtx::Ilu::Lit);
        equal = equal && same_writes(step.ilu, i.ilu_temporary, i.ilu_mask, i.output_from_ilu, i);
    }
    return true;
}

// From test/disassembler/test_basic.cpp of nv2a_vsh_cpu (Unlicense): words that came out of the console's own compiler and of nxdk's.
static constexpr std::array<uint32_t, 4> kKnown[] = {
    {0, 0x0020161B, 0x0836106C, 0x2070F858}, {0, 0x0087601B, 0xC400286C, 0x3070E801}, {0, 0x00EC801B, 0x0836186C, 0x20702800}, {0, 0x008EA0AA, 0x05541FFC, 0x32000FF8},
    {0, 0x008EA0AA, 0x0554BFFD, 0x72000000}, {0, 0x01A00000, 0x0436106C, 0x20700FF8}, {0, 0x006F20BF, 0x9C001456, 0x7C000002}, {0, 0x0400001B, 0x083613FC, 0x2070F82C},
    {0, 0x0047401A, 0xC434186C, 0x2070E800}, {0, 0x0240081B, 0x1436186C, 0x2F20F824}, {0, 0x0420061B, 0x083613FC, 0x5011F818}, {0, 0x08EC001B, 0x64361800, 0x90A88800},
    {0, 0x00EC401B, 0x64365800, 0x28002800}, {0, 0x00C1481B, 0x0836186C, 0x2070C078}, {0, 0x0400001B, 0x0836106C, 0x903F0FF8}, {0, 0x0400001B, 0x0836106C, 0xD04F0FF8},
    {0, 0x0400001B, 0x0836106E, 0xD05F0FF8}, {0, 0x0400001B, 0x0836106F, 0x106F0FF8},
};

TEST_CASE(known_words) {
    for (const auto& words : kKnown) {
        bool equal = false;
        CHECK(compare(words, equal));
        CHECK(equal);
        if (!equal) std::printf("    %08x %08x %08x\n", words[1], words[2], words[3]);
    }
}

// What a few of them say.
TEST_CASE(known_meaning) {
    const vtx::Instruction paired = vtx::decode(0x0420061B, 0x083613FC, 0x5011F818);                // mov oD0, v3 + rcp r1.w, r1.w
    CHECK(paired.mac == vtx::Mac::Mov);
    CHECK(paired.ilu == vtx::Ilu::Rcp);
    CHECK(paired.a.from == vtx::From::Input);
    CHECK_EQ(paired.a.index, 3);
    CHECK_EQ(paired.output, 3);
    CHECK_EQ(paired.output_mask, 15);
    CHECK(!paired.to_constant);
    CHECK_EQ(paired.ilu_temporary, 1);
    CHECK_EQ(paired.ilu_mask, 8);
    CHECK(paired.c.from == vtx::From::Temporary);
    CHECK_EQ(paired.c.index, 1);
    CHECK_EQ(paired.c.swizzle[0], 3);

    const vtx::Instruction address = vtx::decode(0x01A00000, 0x0436106C, 0x20700FF8);                // arl a0, r0.x
    CHECK(address.mac == vtx::Mac::Arl);
    CHECK_EQ(address.mac_mask, 0);
    CHECK_EQ(address.output_mask, 0);

    const vtx::Instruction constant = vtx::decode(0x00C1481B, 0x0836186C, 0x2070C078);               // dph c[15].xy, v4, c[10]
    CHECK(constant.mac == vtx::Mac::Dph);
    CHECK(constant.to_constant);
    CHECK_EQ(constant.output, 15);
    CHECK_EQ(constant.output_mask, 3);
}

TEST_CASE(words_at_random) {
    Random random(20);
    unsigned taken = 0, different = 0;
    for (unsigned n = 0; n < 200000; ++n) {
        const std::array<uint32_t, 4> words{0, random.below(0xFFFFFFFF) & 0x0FFFFFFF, random.below(0xFFFFFFFF), random.below(0xFFFFFFFF)};
        bool equal = false;
        if (!compare(words, equal)) continue;
        ++taken;
        if (!equal && ++different <= 5) std::printf("    %08x %08x %08x\n", words[1], words[2], words[3]);
    }
    CHECK(taken > 150000);
    CHECK_EQ(different, 0u);
}

// The assembler of these tests makes the same words as others do.
TEST_CASE(assembler) {
    const auto is = [](const Slot& s, uint32_t w1, uint32_t w2, uint32_t w3) { return s.w[1] == w1 && s.w[2] == w2 && s.w[3] == w3; };
    CHECK(is(Slot().mac(Mac::Mov, v(0)).to_o(0, "xyzw").last(), 0x0020001B, 0x0836106C, 0x2070F801));
    CHECK(is(Slot().mac(Mac::Mov, v(11)).to_o(11, "xyzw"), 0x0020161B, 0x0836106C, 0x2070F858));
    CHECK(is(Slot().ilu(Ilu::Rcp, v(0).s("w")).to_o(5, "xyzw", true), 0x0400001B, 0x083613FC, 0x2070F82C));
    CHECK(is(Slot().mac(Mac::Mov, v(3)).to_o(3, "xyzw").ilu(Ilu::Rcp, r(1).s("w")).ilu_to_r(1, "w"), 0x0420061B, 0x083613FC, 0x5011F818));
}

TEST_CASE(program_in_memory) {
    KelvinState s;
    const Slot nop, move = Slot().mac(Mac::Mov, v(6)).to_o(3, "xyzw"), sum = Slot().mac(Mac::Add, v(2), c(4)).to_r(1, "x"), product = Slot().mac(Mac::Mul, r(1), v(9)).to_o(0, "xyzw");
    s.program[3] = move.w;
    s.program[4] = sum.w;
    s.program[5] = Slot(product).last().w;
    s.program[6] = move.w;                                          // of another program
    const std::vector<uint32_t> words = vtx::program_words(s.program, 3);
    CHECK_EQ(words.size(), size_t(9));
    CHECK_EQ(words[0], move.w[1]);
    CHECK_EQ(words[8], product.w[3] | 1);
    CHECK_EQ(vtx::attributes_read(words), 1u << 6 | 1u << 2 | 1u << 9);
    CHECK_EQ(vtx::decode_program(words).size(), size_t(3));
    CHECK_EQ(vtx::program_words(s.program, 4).size(), size_t(6));
    CHECK_EQ(vtx::program_words(s.program, 6).size(), size_t(3));   // it never ends; the empty rest is left out
    CHECK_EQ(vtx::program_words(s.program, 200).size(), size_t(0));
    CHECK(nop.w[1] >> 21 == 0);
}

TEST_MAIN_BEGIN
    RUN(known_words);
    RUN(known_meaning);
    RUN(words_at_random);
    RUN(assembler);
    RUN(program_in_memory);
TEST_MAIN_END
