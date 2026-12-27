// What the parts of the kernel owe each other: every export has one owner, a family's state is its own, an exception of the kernel reaches whoever delivers them.
#include "kernel.hpp"
#include "nue_test.h"

#include <cstdio>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::system;

TEST_CASE(one_owner) {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    for (const uint32_t ordinal : bridge.exports().twice()) std::printf("  provided twice: %s\n", std::string(loader::find_export(ordinal)->name).c_str());
    CHECK(bridge.exports().twice().empty());
    unsigned there = 0, all = 0;
    std::string missing;
    for (const loader::KernelExport& e : loader::kKernelExports) {
        ++all;
        if (bridge.exports().provided(e.ordinal)) ++there;
        else missing += " " + std::string(e.name);
    }
    std::printf("  %u of %u exports. Missing:%s\n", there, all, missing.c_str());
    CHECK_EQ(all, 371u);
    CHECK(there >= 14);
}

TEST_CASE(state_by_type) {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    Kernel& k = system.kernel();
    struct A { int n = 3; };
    struct B { int n = 5; };
    k.state<A>().n = 4;
    CHECK_EQ(k.state<A>().n, 4);
    CHECK_EQ(k.state<B>().n, 5);
}

TEST_CASE(second_view) {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    Kernel& k = system.kernel();
    const uint32_t page = bridge.memory().allocate_contiguous(4096);
    *k.ptr<uint32_t>(page) = 77;
    CHECK_EQ(*k.ptr(Guest<uint32_t>{page - kRamBegin + kWriteCombined}), 77u);
    CHECK(k.ptr(Guest<uint32_t>{}) == nullptr);
}

TEST_CASE(raises) {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    uint32_t from = 0, code = 0;
    bridge.on_exception = [&](X86Context&, uint32_t address, uint32_t status) { from = address; code = status; };
    X86Context& ctx = bridge.processor().current().ctx;
    ctx.esp.u32 -= 4;
    *system.kernel().ptr<uint32_t>(ctx.esp.u32) = 0x00012345;                       // the return address of the kernel function that is running
    system.kernel().raise(ctx, kStatusMutantNotOwned);
    ctx.esp.u32 += 4;
    CHECK_EQ(from, 0x00012345u);
    CHECK_EQ(code, uint32_t(kStatusMutantNotOwned));
}

TEST_MAIN_BEGIN
    RUN(one_owner);
    RUN(state_by_type);
    RUN(second_view);
    RUN(raises);
TEST_MAIN_END
