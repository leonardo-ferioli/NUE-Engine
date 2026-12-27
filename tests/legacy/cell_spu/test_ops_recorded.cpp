// The results of a console, as one number for each instruction and set of operands.
//
// ps3autotests (https://github.com/RPCS3/ps3autotests at b5cff06, GPL-2.0) has the output of three SPU programs that somebody ran on a PlayStation 3: tests/cpu/spu_alu, spu_fpu and
// spu_generic, 350,000 results. None of these files is here. A digest goes over all results of an instruction in the order of the console's program. They were computed outside this
// repository by a model on whole numbers that was compared with the files line by line: 188,694 lines of spu_alu and spu_fpu and 163,491 of spu_generic say what it says. 34 lines
// are damaged in the files, by the connection they came through; there the digest holds what the model says, and for rotmi, in whose place spu_alu ran roti by mistake. spu_fpu shows only the upper 20 bits of the fraction of a single, and
// spu_generic, whose operands are the sets kFloatRows and kDoublePairs, shows all.
//
// test_ops_recorded_files.cpp reads the files themselves, where there is a checkout.
#include "nue_test.h"
#include "reference_recorded.hpp"

#include <iterator>

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
using isa::Op;

// The numbers that were tried with an instruction, as isa::decode() gives them.
std::vector<int32_t> numbers_tried(const Case& c) {
    switch (c.shape()) {
        case isa::Shape::TAI: return c.op == Op::ceqbi || c.op == Op::cgtbi || c.op == Op::clgtbi ? std::vector<int32_t>{0, 1, 255, -128} : std::vector<int32_t>{0, 1, 511, -512};
        case isa::Shape::TAN: case isa::Shape::TAM: return {0, 1, 127, -64};
        case isa::Shape::TAF: return {155, 154, 151, 28};
        case isa::Shape::TAS: return {173, 172, 169, 46};
        default: return {0};
    }
}

struct Digest { Op op; Set set; uint64_t value; };
const Digest kDigests[] = {
    {Op::ah, kInts, 0x45237CEA0C765CFDull}, {Op::ahi, kInts, 0xC50FB26C4D272765ull}, {Op::a, kInts, 0xC1BD31A8CD53BBB1ull}, {Op::ai, kInts, 0x24D6AF5CEC29A505ull},
    {Op::sfh, kInts, 0x790B99CCC1DB65FDull}, {Op::sfhi, kInts, 0x0EAD223BFF561D35ull}, {Op::sf, kInts, 0x5B828D2B2D38FE79ull}, {Op::sfi, kInts, 0x806F5EB324A1DB25ull},
    {Op::addx, kInts, 0x3113A6BF56E57A79ull}, {Op::cg, kInts, 0x53639C2F06D8DB55ull}, {Op::cgx, kInts, 0x6F35F16681FCD9D5ull}, {Op::sfx, kInts, 0x7F5A799B75A95B61ull},
    {Op::bg, kInts, 0xB294320661BF0B25ull}, {Op::bgx, kInts, 0x6AB0FF063DF5F6C5ull}, {Op::mpy, kInts, 0x5A287481CB23A1A9ull}, {Op::mpyu, kInts, 0x008F532DD1753E95ull},
    {Op::mpyi, kInts, 0x9B273849B543B20Dull}, {Op::mpyui, kInts, 0xF64B9F2A727AD7D5ull}, {Op::mpya, kInts, 0xB2DFC16A2F2B9C47ull}, {Op::mpyh, kInts, 0xBA003655B469337Dull},
    {Op::mpys, kInts, 0xDC5849268D9B4B21ull}, {Op::mpyhh, kInts, 0x543E193D393C3A99ull}, {Op::mpyhha, kInts, 0x350BBBAB73A1DBE1ull}, {Op::mpyhhu, kInts, 0x2606B41E75A6B9E5ull},
    {Op::mpyhhau, kInts, 0x84706C39C63F2E7Full}, {Op::clz, kInts, 0xC80A19B6C5D44CC5ull}, {Op::cntb, kInts, 0x7A15B532E7519645ull}, {Op::avgb, kInts, 0x8937387284AAA6DDull},
    {Op::absdb, kInts, 0x330617B05A8D6035ull}, {Op::sumb, kInts, 0xF0BC4B8496331595ull}, {Op::xsbh, kInts, 0xF8F5CB32310764B5ull}, {Op::xshw, kInts, 0x49AE95F897F9DEF5ull},
    {Op::xswd, kInts, 0xB1442B8B5C8F835Dull}, {Op::and_, kInts, 0xFBD7D8EE1D01E115ull}, {Op::andc, kInts, 0xEE090E37D2C3DB51ull}, {Op::andbi, kInts, 0x4CE47089FEF7A96Dull},
    {Op::andhi, kInts, 0xEC9CA923BC7F9BBDull}, {Op::andi, kInts, 0xFC17BF169E18D0E5ull}, {Op::or_, kInts, 0x93DF8B58399D51C5ull}, {Op::orc, kInts, 0x4BA22FF3FD4BC201ull},
    {Op::orbi, kInts, 0x27824F2D6BE33B45ull}, {Op::orhi, kInts, 0xC12980FABD7907FDull}, {Op::ori, kInts, 0xC059CDAB27220B0Dull}, {Op::orx, kInts, 0xF95C81D79DCB0CCCull},
    {Op::xor_, kInts, 0xD0BC5C9B95E3949Dull}, {Op::xorbi, kInts, 0x6C94E489900B4A75ull}, {Op::xorhi, kInts, 0x740B291BF9C76665ull}, {Op::xori, kInts, 0x7DD1F7DFB243E855ull},
    {Op::nand, kInts, 0xD1B0CE673E2050CDull}, {Op::nor, kInts, 0xDC14C41EC260EE85ull}, {Op::eqv, kInts, 0xE39B949B26AA4E65ull}, {Op::fsmb, kInts, 0x48C6B18279941BA7ull},
    {Op::fsmh, kInts, 0x9A19BA5091468861ull}, {Op::fsm, kInts, 0x469389C0505FB7B9ull}, {Op::gbb, kInts, 0x9EC1EB683B048171ull}, {Op::gbh, kInts, 0xDE73FBEBD7E16665ull},
    {Op::gb, kInts, 0xAFA349370EC564E5ull}, {Op::selb, kInts, 0xB359106EB98F8B00ull}, {Op::shufb, kInts, 0xAE4D4846BCB775DDull}, {Op::shlh, kInts, 0x376C84EFE9312571ull},
    {Op::shlhi, kInts, 0x1E196DCBD6047905ull}, {Op::shl, kInts, 0xB8067E6380C410C1ull}, {Op::shli, kInts, 0x47F08F089C265BBDull}, {Op::shlqbi, kInts, 0x8DB2EB0E8BF14428ull},
    {Op::shlqbii, kInts, 0xDC7D98082C08D4C8ull}, {Op::shlqby, kInts, 0x39B7EECA21DE5AE9ull}, {Op::shlqbyi, kInts, 0x95CA7734DD7756CEull},
    {Op::shlqbybi, kInts, 0x0E49A27841705CB7ull}, {Op::roth, kInts, 0x82938CF3F3C320ADull}, {Op::rothi, kInts, 0x051BA01504FFF42Dull}, {Op::rot, kInts, 0x0C6FE0971DB441E5ull},
    {Op::roti, kInts, 0x0248BB6A5FB48FEDull}, {Op::rotqby, kInts, 0x7C21512F5D768245ull}, {Op::rotqbyi, kInts, 0xC00215BF32532865ull},
    {Op::rotqbybi, kInts, 0xA58065A53CE0D805ull}, {Op::rotqbi, kInts, 0x28B6813DCCF157B5ull}, {Op::rotqbii, kInts, 0x5E8C1CB8F077EAFDull},
    {Op::rothm, kInts, 0xA2E3F827FCEE0769ull}, {Op::rothmi, kInts, 0xF8B1F4359263F255ull}, {Op::rotm, kInts, 0xC0374014D94071C1ull}, {Op::rotmi, kInts, 0x6734C0523480F155ull},
    {Op::rotqmby, kInts, 0x949D27E21D743ACAull}, {Op::rotqmbyi, kInts, 0x35221A9DF49126D7ull}, {Op::rotqmbybi, kInts, 0x5DDF23E9E66B21E7ull},
    {Op::rotqmbi, kInts, 0x0D695AB33F5B31E1ull}, {Op::rotqmbii, kInts, 0x8242513C698A78A9ull}, {Op::rotmah, kInts, 0x8903124C7A758145ull},
    {Op::rotmahi, kInts, 0x9CC44536FB09C65Dull}, {Op::rotma, kInts, 0x9405163A6358DF39ull}, {Op::rotmai, kInts, 0xFDCF48CB6BF3D725ull}, {Op::ceqb, kInts, 0x0D63AAE9ED3AE989ull},
    {Op::ceqbi, kInts, 0xF600ADA8C1F88CB5ull}, {Op::ceqh, kInts, 0x80228380DE0274C9ull}, {Op::ceqhi, kInts, 0xF018C0B11B680DEDull}, {Op::ceq, kInts, 0xA5668F166C7B8915ull},
    {Op::ceqi, kInts, 0x606A6F3BA6534E05ull}, {Op::cgtb, kInts, 0x3C574E0AC56CE929ull}, {Op::cgtbi, kInts, 0xDDE9E5967D28B305ull}, {Op::cgth, kInts, 0xB3A39E3EDEE6FEA5ull},
    {Op::cgthi, kInts, 0xEC593AA69E4BB545ull}, {Op::cgt, kInts, 0xA72740180CAD8CCDull}, {Op::cgti, kInts, 0xA3AE11B9EB1A32E5ull}, {Op::clgtb, kInts, 0x5E8D6B17E5C2A999ull},
    {Op::clgtbi, kInts, 0xB9874959AB93D42Dull}, {Op::clgth, kInts, 0x719C18DE030E19C9ull}, {Op::clgthi, kInts, 0x383B9EED6F63E735ull}, {Op::clgt, kInts, 0x8625507BFE3709B5ull},
    {Op::clgti, kInts, 0x59D69172504F8275ull}, {Op::fa, kFloats, 0xF22D063BCF822759ull}, {Op::fa, kFloatRows, 0xE57904E497FDF2ADull}, {Op::fs, kFloats, 0xE95A5AB717EBEE2Dull},
    {Op::fs, kFloatRows, 0x48740CA5F85AA969ull}, {Op::fm, kFloats, 0x2E5FD819DD7A18D1ull}, {Op::fm, kFloatRows, 0x2BD68632D597AFD2ull}, {Op::fma, kFloats, 0x974EF73308A7EB9Dull},
    {Op::fma, kFloatRows, 0x75932118A0E0D894ull}, {Op::fnms, kFloats, 0x23D2F4855B6B8E99ull}, {Op::fnms, kFloatRows, 0xD7B2A9D09A342D20ull},
    {Op::fms, kFloats, 0xC8A672814274ED19ull}, {Op::fms, kFloatRows, 0x0B7E5B8D1303E7A0ull}, {Op::frest, kFloats, 0x0F032029F7307F05ull},
    {Op::frest, kFloatRows, 0xB35EF1335EDA58A9ull}, {Op::frsqest, kFloats, 0xED724781F1441525ull}, {Op::frsqest, kFloatRows, 0xD6732D464A19339Bull},
    {Op::fi, kFloats, 0x46FE0BA128E9F345ull}, {Op::fi, kFloatRows, 0x5B701A209C5E8A4Dull}, {Op::csflt, kInts, 0x3630B5B67C2178BDull}, {Op::cflts, kFloats, 0x34AA7EAD02EEA115ull},
    {Op::cuflt, kInts, 0x2F8857CDDC1FF89Dull}, {Op::cfltu, kFloats, 0xF7855E6450E11CD5ull}, {Op::fceq, kFloats, 0x048C77DCE8F53205ull},
    {Op::fceq, kFloatRows, 0x046677B18F19BA75ull}, {Op::fcmeq, kFloats, 0x695B0FFF9C3D7FA5ull}, {Op::fcmeq, kFloatRows, 0x599F6A2F019235DDull},
    {Op::fcgt, kFloats, 0xA08A0115C7462FB5ull}, {Op::fcgt, kFloatRows, 0xA2F8D040B31B67FDull}, {Op::fcmgt, kFloats, 0x940B34FE19FADB65ull},
    {Op::fcmgt, kFloatRows, 0xE9D3778825F0A4C9ull}, {Op::dfa, kDoubles, 0x005A0731D82AD584ull}, {Op::dfa, kDoublePairs, 0x3C807CAE3730FAA9ull},
    {Op::dfs, kDoubles, 0x9A8ED29F752EEBA2ull}, {Op::dfs, kDoublePairs, 0xEFC4540F9BBC5731ull}, {Op::dfm, kDoubles, 0x250CE3A23CC808A5ull},
    {Op::dfm, kDoublePairs, 0x15D2830D79A320BDull}, {Op::dfma, kDoubles, 0xB318D932827C6D0Cull}, {Op::dfma, kDoublePairs, 0x482363E65F7630F1ull},
    {Op::dfms, kDoubles, 0xC19E188BB6848327ull}, {Op::dfms, kDoublePairs, 0xC8A96C43CF2347D5ull}, {Op::dfnms, kDoubles, 0xF8E7F2ACB0CD35A7ull},
    {Op::dfnms, kDoublePairs, 0xA6244AAFE9C30CD5ull}, {Op::dfnma, kDoubles, 0x6BBAC4E32FE8238Cull}, {Op::dfnma, kDoublePairs, 0xB97F15D9177444F1ull},
    {Op::fesd, kFloats, 0xF85DC16CA653575Dull}, {Op::fesd, kFloatRows, 0xD5F3C15E1BB670C9ull}, {Op::frds, kDoubles, 0x1010C6DAAA3B2F69ull},
    {Op::frds, kDoublePairs, 0x34F2E0ADF183DB0Dull},
};

template <class F> void every_combination(const Case& c, Set s, F f) {
    const int count = operands(c);
    const size_t n = size_of(s);
    for (const int32_t imm : numbers_tried(c))
        for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < (count > 1 ? n : 1); ++j) for (size_t k = 0; k < (count > 2 ? n : 1); ++k)
            f(operand(s, i, 0, count), operand(s, j, 1, count), operand(s, k, 2, count), imm);
}
uint64_t add(uint64_t digest, const Quad& r) { for (const uint8_t x : r.b) digest = (digest ^ x) * 0x100000001B3ull; return digest; }
constexpr uint64_t kStart = 0xCBF29CE484222325ull;
}  // namespace

TEST_CASE(digests) {
    const std::vector<Case> exact = exact_cases();
    size_t results = 0;
    const uint32_t before = spu_host_mode_enter();
    for (const Digest& d : kDigests) {
        const Case& c = case_of(d.op);
        const Case* twin = nullptr;
        for (const Case& x : exact) if (x.op == d.op) twin = &x;
        uint64_t mine = kStart, reference_s = kStart, twin_s = kStart;
        every_combination(c, d.set, [&](const SPURegister& a, const SPURegister& b, const SPURegister& t, int32_t imm) {
            SPURegister r{}, f{};
            c.run(r, f, a, b, t, imm);
            mine = add(mine, reference::quad(r));
            Quad want, wf;
            c.want(want, wf, reference::quad(a), reference::quad(b), reference::quad(t), imm);
            reference_s = add(reference_s, want);
            if (twin) twin->run(r, f, a, b, t, imm), twin_s = add(twin_s, reference::quad(r));
            ++results;
        });
        CHECK(mine == d.value);
        CHECK(reference_s == d.value);
        if (twin) CHECK(twin_s == d.value);
        if (mine != d.value || reference_s != d.value) std::printf("  %s, set %d: %016llX, the reference %016llX, a console %016llX\n", c.name(), int(d.set), (unsigned long long)mine, (unsigned long long)reference_s, (unsigned long long)d.value);
    }
    spu_host_mode_leave(before);
    std::printf("  %zu digests over %zu results\n", std::size(kDigests), results);
}

TEST_MAIN_BEGIN
RUN(digests);
TEST_MAIN_END
