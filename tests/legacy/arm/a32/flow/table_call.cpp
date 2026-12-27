// A call whose callee comes back at a place of its own choice, written by hand as the tool writes it: in a loop, so that a frame that stayed behind each time would soon be
// one too many.
#define A32_ARCH 4
#define A32_MODEL Pages
#include "nue_legacy/arm/a32/code.h"
#include "nue_test.h"

using namespace nue::legacy::arm;

static bool g_drop;                                                         // the callee leaves without the host's frames
A32_FUNC(chooses) {                                                         // bit 0 of r0 says where to go on; from 100000 on it does what no table says
    if (g_drop && c.r[0] % 7 == 0) c.leaving = 1;
    A32_RETURN(c.r[0] >= 100000 ? 0x5000u : c.r[0] & 1 ? 0x2110u : 0x2100u);
}
A32_FUNC(loops) {
    switch (c.r[15]) {
        case 0x2100u: goto L_00002100;
        case 0x2110u: goto L_00002110;
    }
L_00002000: ;
    {
        A32_CALL_OPEN(chooses, 0x3000u, 0x2004u);
        switch (A32_CAME_BACK_TO) {
        case 0x2100u: A32_CALL_DONE;
        goto L_00002100;
        case 0x2110u: A32_CALL_DONE;
        goto L_00002110;
        }
        A32_CALL_CLOSE(0x2004u);
        A32_JUMP(0x2004u);
    }
L_00002100: ;
    c.r[1] = c.r[1] + 1;
    c.r[0] = c.r[0] + 1;
    goto L_00002000;
L_00002110: ;
    c.r[2] = c.r[2] + 1;
    c.r[0] = c.r[0] + 1;
    goto L_00002000;
}
A32_FUNC(ends) { A32_RETURN(kA32HostKey); }

TEST_CASE(many_times) {
    for (const bool drop : {false, true}) {
        g_drop = drop;
        A32Code code;
        code.set(0x2000, &loops);
        code.set(0x2100, &loops);
        code.set(0x2110, &loops);
        code.set(0x3000, &chooses);
        code.set(0x5000, &ends);
        A32Core core(a32_default_host(), 8);
        A32Context& c = core.c;
        c.code = &code;
        CHECK(a32_run(c, nullptr, 0x2000, kA32HostKey));
        CHECK_EQ(c.r[0], 100000u);
        CHECK_EQ(c.r[1], 50000u);
        CHECK_EQ(c.r[2], 50000u);
        CHECK_EQ(c.depth, 0u);
    }
}

TEST_MAIN_BEGIN
RUN(many_times);
TEST_MAIN_END
