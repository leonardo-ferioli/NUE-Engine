// What the parts of the kernel owe each other: every one of the 371 exports is there and has one owner, a family's state is its own, an exception of the kernel reaches whoever
// delivers them. And the exports of the folders dbg, hal, ex, xe and av by number, with memory behind each variable.
#include "test_core.hpp"

#include <algorithm>

using namespace core_test;

TEST_CASE(one_owner) {
    Console c;
    Exports& e = c.bridge.exports();
    for (const uint32_t ordinal : e.twice()) std::printf("  provided twice: %s\n", std::string(loader::find_export(ordinal)->name).c_str());
    CHECK(e.twice().empty());
    unsigned there = 0, all = 0;
    std::string missing;
    for (const loader::KernelExport& x : loader::kKernelExports) {
        ++all;
        if (e.provided(x.ordinal)) ++there;
        else missing += " " + std::string(x.name);
    }
    if (there != all) std::printf("  %u of %u exports. Missing:%s\n", there, all, missing.c_str());
    CHECK_EQ(all, 371u);
    CHECK_EQ(there, all);
}

TEST_CASE(of_the_core) {
    static constexpr uint32_t kOurs[] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 18, 19, 20, 21, 24, 25, 28, 29, 32, 33, 34, 38, 39, 43, 44, 45, 46, 47, 48, 49, 50, 56, 57, 58, 252, 253, 327, 328, 329, 330, 331, 332, 333, 334,
        358, 360, 365, 366,
        16, 22, 30, 31, 40, 41, 42, 64, 70, 71, 88, 89, 102, 120, 154, 156, 157, 162, 164, 240, 245, 249, 259, 321, 322, 323, 324, 325, 326, 353, 354, 355, 356, 357,
    };
    CHECK_EQ(std::size(kOurs), size_t(85));
    Console c;
    for (const uint32_t ordinal : kOurs) {
        const bool there = c.bridge.exports().provided(ordinal);
        if (!there) std::printf("  missing: %s\n", std::string(loader::find_export(ordinal)->name).c_str());
        CHECK(there);
    }
    // Every variable of the table has memory behind it, and no two share it.
    std::vector<uint32_t> variables;
    for (const loader::KernelExport& x : loader::kKernelExports) {
        if (x.kind != loader::ExportKind::Data) continue;
        variables.push_back(c.bridge.exports().address(x.ordinal));
        CHECK(c.bridge.memory().mapped(variables.back(), 4));
    }
    CHECK_EQ(variables.size(), size_t(34));
    std::sort(variables.begin(), variables.end());
    CHECK(std::adjacent_find(variables.begin(), variables.end()) == variables.end());
}

TEST_CASE(state_by_type) {
    Console c;
    struct A { int n = 3; };
    struct B { int n = 5; };
    c.k.state<A>().n = 4;
    CHECK_EQ(c.k.state<A>().n, 4);
    CHECK_EQ(c.k.state<B>().n, 5);
}

TEST_CASE(second_view) {
    Console c;
    const uint32_t page = c.bridge.memory().allocate_contiguous(4096);
    c.word(page) = 77;
    CHECK_EQ(*c.k.ptr(Guest<uint32_t>{page - kRamBegin + kWriteCombined}), 77u);
    CHECK(c.k.ptr(Guest<uint32_t>{}) == nullptr);
}

TEST_CASE(raises) {
    Console c;
    uint32_t from = 0, code = 0;
    c.bridge.on_exception = [&](X86Context&, uint32_t address, uint32_t status) { from = address; code = status; };
    c.ctx.esp.u32 -= 4;
    c.word(c.ctx.esp.u32) = kBack;                          // the return address of the kernel function that is running
    c.k.raise(c.ctx, kStatusMutantNotOwned);
    c.ctx.esp.u32 += 4;
    CHECK_EQ(from, kBack);
    CHECK_EQ(code, uint32_t(kStatusMutantNotOwned));
}

TEST_CASE(texts) {
    Console c;
    CHECK(c.k.text_at(c.string("one\ntwo")) == "one\ntwo" && c.k.text_at(c.string("abcdef"), 3) == "abc" && c.k.text_at(0).empty() && c.k.text_at(0x7FFD0000).empty());
    CHECK(Kernel::hex(0xBEEF) == "0000BEEF" && Kernel::hex(7, 2) == "07");
    c.k.log_once("said once");
    c.k.log_once("said once");
    CHECK_EQ(std::count(c.log.begin(), c.log.end(), "said once"), 1);
}

TEST_MAIN_BEGIN
    RUN(one_owner);
    RUN(of_the_core);
    RUN(state_by_type);
    RUN(second_view);
    RUN(raises);
    RUN(texts);
TEST_MAIN_END
