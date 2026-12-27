#include "run.hpp"

namespace integer_test {

void run_stack_games(Run& r) {
    X86Context& c = r.ctx();
    for (const uint32_t bytes : {0u, 4u, 64u, 0x5000u}) CHECK_EQ(r.call("allocates", {bytes}), bytes + 0x1234);
    CHECK_EQ(r.call("framed", {21}), 42u);
    CHECK_EQ(r.call("own_address"), r.guest.labels.at("own_address.behind"));
    CHECK_EQ(r.call("jump_by_ret", {5}), 105u);
    CHECK_EQ(r.call("jump_and_pop", {6}), 106u);
    CHECK_EQ(r.call("jump_by_register", {r.guest.labels.at("second"), 77}), 77u);
    CHECK_EQ(r.stops("jump_by_register", {kData + 0x800, 0}), kData + 0x800);        // neither a function nor behind a call: named, not taken for a return
    CHECK_EQ(r.call("push_forms"), 0xFFFFu + 79);

    const uint32_t esp = c.esp.u32 - 8;                              // one argument and the return address
    c.ecx.u32 = 0x22222222;
    c.edx.u32 = 0x33333333;
    CHECK_EQ(r.call("push_all", {kData}), kData);
    const uint32_t image[] = {0xB0B0B0B7, 0xB0B0B0B6, 0xB0B0B0B5, esp, 0xB0B0B0B3, 0x33333333, 0x22222222, kData};
    for (uint32_t n = 0; n < 8; ++n) CHECK_EQ(r.guest.get(kData + 4 * n), image[n]);
    CHECK(c.ecx.u32 == 0x22222222 && c.edx.u32 == 0x33333333);

    CHECK_EQ(r.call("enters", {0xCAFE}), 0xCAFEu);
    CHECK_EQ(r.call("flags_through_the_stack", {0x00200ED5}), 0x00200ED7u);
    CHECK_EQ(r.call("flags_through_the_stack", {0x00000200}), 0x00000202u);
    CHECK(r.machine.heard.empty());                                  // the interrupt flag was on all the time
    CHECK_EQ(r.call("flags_through_the_stack", {0}), 2u);
    CHECK_STR(r.machine.heard.c_str(), "-");
}

}  // namespace integer_test
