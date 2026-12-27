#include "run.hpp"

namespace integer_test {

void run_switch(Run& r) {
    const uint32_t want[] = {41, 80, 39, 41, 1040, 99, 99};          // 4: a target that the configuration does not have, answered by the function table
    for (uint32_t n = 0; n < 7; ++n) CHECK_EQ(r.call("choose", {n, 40}), want[n]);
    CHECK_EQ(r.call("choose", {0xFFFFFFFF, 40}), 99u);
    // The table in memory decides, not the one the tool read: another order, and an address that is nothing.
    const uint32_t table = r.guest.labels.at("choose.table");
    r.guest.put(table, 0x18040);
    r.guest.put(table + 4, kData);
    CHECK_EQ(r.call("choose", {0, 40}), 39u);
    CHECK_EQ(r.stops("choose", {1, 40}), kData);
    CHECK_EQ(r.call("countdown", {1}), 1u);
    CHECK_EQ(r.call("countdown", {500}), 500u);
}

}  // namespace integer_test
