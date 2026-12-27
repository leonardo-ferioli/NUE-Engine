#include "analyse/accesses.hpp"

#include <array>

namespace nue::legacy::ppc::tool::analysis {
namespace {
using Table = std::array<Access, size_t(Op::count)>;

Table make() {
    Table t{};
    const auto four = [&t](Op plain, Op update, Op indexed, Op both, uint8_t bytes, bool store, bool general, bool sign = false) {
        t[size_t(plain)] = {Access::D, bytes, store, false, general, sign};
        t[size_t(update)] = {Access::D, bytes, store, true, general, sign};
        t[size_t(indexed)] = {Access::Indexed, bytes, store, false, general, sign};
        t[size_t(both)] = {Access::Indexed, bytes, store, true, general, sign};
    };
    four(Op::lbz, Op::lbzu, Op::lbzx, Op::lbzux, 1, false, true);
    four(Op::lhz, Op::lhzu, Op::lhzx, Op::lhzux, 2, false, true);
    four(Op::lha, Op::lhau, Op::lhax, Op::lhaux, 2, false, true, true);
    four(Op::lwz, Op::lwzu, Op::lwzx, Op::lwzux, 4, false, true);
    four(Op::lfs, Op::lfsu, Op::lfsx, Op::lfsux, 4, false, false);
    four(Op::lfd, Op::lfdu, Op::lfdx, Op::lfdux, 8, false, false);
    four(Op::stb, Op::stbu, Op::stbx, Op::stbux, 1, true, true);
    four(Op::sth, Op::sthu, Op::sthx, Op::sthux, 2, true, true);
    four(Op::stw, Op::stwu, Op::stwx, Op::stwux, 4, true, true);
    four(Op::stfs, Op::stfsu, Op::stfsx, Op::stfsux, 4, true, false);
    four(Op::stfd, Op::stfdu, Op::stfdx, Op::stfdux, 8, true, false);
    four(Op::psq_l, Op::psq_lu, Op::psq_lx, Op::psq_lux, 8, false, false);
    four(Op::psq_st, Op::psq_stu, Op::psq_stx, Op::psq_stux, 8, true, false);
    for (const Op op : {Op::psq_l, Op::psq_lu, Op::psq_st, Op::psq_stu}) t[size_t(op)].offset = Access::Pair;
    t[size_t(Op::lwa)] = {Access::Ds, 4, false, false, true, true};
    t[size_t(Op::lwax)] = {Access::Indexed, 4, false, false, true, true};
    t[size_t(Op::lwaux)] = {Access::Indexed, 4, false, true, true, true};
    t[size_t(Op::ld)] = {Access::Ds, 8, false, false, true, false};
    t[size_t(Op::ldu)] = {Access::Ds, 8, false, true, true, false};
    t[size_t(Op::ldx)] = {Access::Indexed, 8, false, false, true, false};
    t[size_t(Op::ldux)] = {Access::Indexed, 8, false, true, true, false};
    t[size_t(Op::std)] = {Access::Ds, 8, true, false, true, false};
    t[size_t(Op::stdu)] = {Access::Ds, 8, true, true, true, false};
    t[size_t(Op::stdx)] = {Access::Indexed, 8, true, false, true, false};
    t[size_t(Op::stdux)] = {Access::Indexed, 8, true, true, true, false};
    // Stored with its bytes turned round, or out of a floating-point register: nobody reads an address out of it again.
    t[size_t(Op::sthbrx)] = {Access::Indexed, 2, true, false, false, false};
    t[size_t(Op::stwbrx)] = {Access::Indexed, 4, true, false, false, false};
    t[size_t(Op::stdbrx)] = {Access::Indexed, 8, true, false, false, false};
    t[size_t(Op::stfiwx)] = {Access::Indexed, 4, true, false, false, false};
    return t;
}
}  // namespace

const Access* access(Op op) {
    static const Table table = make();
    const Access& a = table[size_t(op)];
    return a.offset == Access::None ? nullptr : &a;
}

int32_t offset_of(const Insn& i, const Access& a) {
    switch (a.offset) {
        case Access::Ds: return i.ds();
        case Access::Pair: return i.ps_offset();
        default: return i.simm();
    }
}

}  // namespace nue::legacy::ppc::tool::analysis
