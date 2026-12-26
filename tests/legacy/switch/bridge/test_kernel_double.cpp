// The kernel that the tests of the Switch's parts use does what they rely on.
#include "../test_kernel.hpp"
#include "nue_test.h"

using namespace nue::legacy;

TEST_CASE(events_and_memory) {
    switch_test::TestKernel k;
    const nx::Kernel::Event e = k.create_event(true);
    CHECK(e.writable && e.readable && e.writable != e.readable);
    k.signal(e.writable);
    CHECK(k.signals[e.readable]->on && k.signals[e.readable]->by_itself);
    k.clear(e.readable);
    CHECK(!k.signals[e.writable]->on);
    std::shared_ptr<nx::Kernel::SharedMemory> m;
    const nx::Handle h = k.create_shared_memory(0x1000, false, m);
    CHECK(h && m && m->bytes == 0x1000 && m->data()[0xFFF] == 0);
    arm::A64Context c{};
    k.svc(c, 0x7F);
    CHECK_EQ(c.x[0], 0x4201u);
    k.calls[0x7F] = [](arm::A64Context& g) { g.x[0] = 5; };
    k.svc(c, 0x7F);
    CHECK_EQ(c.x[0], 5u);
}

TEST_MAIN_BEGIN
RUN(events_and_memory);
TEST_MAIN_END
