// Every form of branch, for either kind of processor. Functions named <kind>_<BO> look at bit gt of cr5 (r4 > 1) and count r3 down in CTR; they return 200 when
// the branch was taken and 100 when it was not. options.toml names the addresses of the first five functions.
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"

#include <cstdio>

inline constexpr uint32_t kDepth = 0xC0000008;

inline int write_flow_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    Code c(cpu, 0x80003100);

    // _restgpr_14_x and _savegpr_14: one instruction per register, entered at the first that is needed. r11: the caller's stack pointer.
    std::vector<Word> restoring, saving;
    for (int r = 14; r <= 31; ++r) { restoring.push_back(i(Op::lwz, r, (r - 32) * 4, 11)); saving.push_back(i(Op::stw, r, (r - 32) * 4, 11)); }
    for (const Word& w : {i(Op::lwz, 0, 4, 11), mtlr(0), mr(1, 11), blr()}) restoring.push_back(w);
    saving.push_back(blr());
    const uint32_t restgpr = c.function("restgpr_14", restoring), savegpr = c.function("savegpr_14", saving);

    // u32 choose(k): 11, 22, or what answer says      u32 choose_address(place): the address itself is the index
    c.skip_to(0x80003200);
    c.function("choose", {mtctr(4), bctr(), li(3, 11), blr(), li(3, 22), blr()});
    c.skip_to(0x80003240);
    c.function("choose_address", {mtctr(3), bctr(), li(3, 11), blr(), li(3, 22), blr()});
    c.skip_to(0x80003300);
    c.function("answer", {li(3, 200), blr()});

    // u32 framed(a, b): a + b + 5, in registers that belong to the caller
    const uint32_t framed = c.here();
    c.function("framed", {mflr(0), i(Op::stw, 0, 4, 1), mr(11, 1), i(Op::stwu, 1, -96, 1), bl_to(framed + 4 * 4, savegpr + 15 * 4), mr(29, 3), mr(30, 4), li(31, 5),
        i(Op::add, 3, 29, 30), i(Op::add, 3, 3, 31), i(Op::addi, 11, 1, 96), raw(0x48000000 | ((restgpr + 15 * 4 - (framed + 11 * 4)) & 0x03FFFFFC))});

    constexpr int kBit = 5 * 4 + 1;
    const Word compare = i(Op::cmpli, 5, 0, 4, 1);
    for (const int bo : {0, 2, 4, 8, 10, 12, 16, 18, 20}) {
        const std::string n = std::to_string(bo);
        c.function("bc_" + n, {mtctr(3), compare, li(3, 100), bc_to(bo, kBit, 2), blr(), li(3, 200), blr()});
        c.function("bclr_" + n, {mtctr(3), compare, li(3, 200), i(Op::bclr, {bo, kBit}), li(3, 100), blr()});
        c.function("bcl_" + n, {mflr(12), mtctr(3), compare, li(3, 100), bc(bo, kBit, "answer", true), mflr(5), mtlr(12), blr()});
        c.function("bclrl_" + n, {mflr(12), mtctr(3), compare, mtlr(5), li(3, 100), i(Op::bclr, {bo, kBit}, tool::kLk), mflr(5), mtlr(12), blr()});
        if (!(bo & 4)) continue;                                                    // the others count CTR, and CTR is the target
        c.function("bcctr_" + n, {mtctr(5), compare, li(3, 100), i(Op::bcctr, {bo, kBit}), blr()});
        c.function("bcctrl_" + n, {mflr(12), mtctr(5), compare, li(3, 100), i(Op::bcctr, {bo, kBit}, tool::kLk), mflr(5), mtlr(12), blr()});
    }
    c.function("pc", {mflr(12), bl_words(1), mflr(3), mtlr(12), blr()});
    c.function("pc_always", {mflr(12), raw(0x429F0005) /* bcl 20,31,.+4 */, mflr(3), mtlr(12), blr()});
    c.function("tail_if_zero", {i(Op::cmpi, 0, 0, 3, 0), bc(12, 2, "answer"), li(3, 100), blr()});

    // Chains of tail calls, n long, that end in the host: by name, a and b in turn, and through CTR.
    std::vector<Target> targets;
    const auto hop = [&](const char* name, Word last) {
        const uint32_t at = c.function(name, {i(Op::addi, 4, 4, 1), i(Op::addi, 3, 3, -1), i(Op::cmpi, 0, 0, 3, 0), mtctr(5), bc_to(12, 2, 0) /* to the host */, last});
        targets.push_back({at + 4 * 4, kPpcAbsolute, kDepth, kPpcAbsolute, 11});
    };
    hop("hop_a", b("hop_b"));
    hop("hop_b", b("hop_a"));
    hop("hop_c", bctr());

    c.function("count_down", {mtctr(3), bdnz(0), blr()});
    // u32 serve(flag, data, rounds): waits for flag, takes data, clears flag
    c.function("serve", {li(6, 0), i(Op::lwz, 7, 0, 3), i(Op::cmpi, 0, 0, 7, 0), beq(-2), i(Op::lwz, 7, 0, 4), i(Op::add, 6, 6, 7), li(7, 0), i(Op::stw, 7, 0, 3),
        i(Op::addi, 5, 5, -1), i(Op::cmpi, 0, 0, 5, 0), bne(-9), mr(3, 6), blr()});

    Program p = c.program(c.address("answer"), 0x80010000, {0, 0}, 0x100);
    p.imports.push_back({kDepth, "host", "depth", 0, false});
    p.targets = targets;
    std::string error;
    if (save(p, std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
