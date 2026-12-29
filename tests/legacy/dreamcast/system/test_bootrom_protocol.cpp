// One request at a time, with a number: what each question is answered, how often, and what frees the place again.
#include "bootrom_support.hpp"
#include "nue_test.h"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;
using namespace nue::legacy::dreamcast::system::bootrom;

namespace { using Words = std::array<uint32_t, 4>; }

TEST_CASE(a_number_for_each_request) {
    ServiceRig rig;
    CHECK_EQ(rig.check(1), kNothing);                              // nobody has asked for anything
    const int32_t id = rig.send(kNop);
    CHECK_EQ(id, 1);
    for (int i = 0; i < 3; ++i) CHECK_EQ(rig.check(id), kWorking); // it waits until the program lets the ROM work
    rig.work();
    CHECK_EQ(rig.check(id), kDone);
    for (uint32_t w : rig.words) CHECK_EQ(w, 0u);
    CHECK_EQ(rig.check(id), kNothing);                             // the end is told once
    CHECK_EQ(rig.send(kNop), 2);
}

TEST_CASE(one_at_a_time) {
    ServiceRig rig;
    const Words read = {45150, 4, kBuffer, 0};
    const int32_t id = rig.send(kReadDma, read);
    CHECK_EQ(rig.send(kNop), 0);                                   // it waits
    rig.work();
    CHECK_EQ(rig.send(kNop), 0);                                   // it reads
    rig.bus.advance(kSeekTime + 4 * kSectorTime);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 1u);
    CHECK_EQ(rig.send(kNop), 0);                                   // it has ended, and nobody has asked how
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.send(kNop), id + 1);
    rig.work();
    CHECK_EQ(rig.check(id + 1), kDone);
}

TEST_CASE(other_numbers) {
    ServiceRig rig;
    const int32_t id = rig.send(kPlayTracks, {3, 3, 0});           // data: this fails
    for (int32_t wrong : {0, id + 1, -1, 1000}) {
        CHECK_EQ(rig.check(wrong), kNothing);
        for (uint32_t w : rig.words) CHECK_EQ(w, 0u);
    }
    rig.work();
    CHECK_EQ(rig.check(id + 1), kNothing);                         // and takes nothing away
    CHECK_EQ(rig.check(id), kFailed);
    CHECK_EQ(rig.words[0], 5u);
    CHECK_EQ(rig.words[1], 0x64u);
    CHECK_EQ(rig.check(id), kNothing);
}

TEST_CASE(commands_that_nobody_knows) {
    ServiceRig rig;
    LogOfHolly log;
    for (uint32_t command : {47u, 47u, 4u, 0u, 200u}) CHECK(rig.failed(command, {}, 5, 0x20));
    CHECK_EQ(log.with("command 47 "), 1u);
    CHECK_EQ(log.with("packet of the program's own"), 1u);
    CHECK_EQ(log.with("command 200 "), 1u);
    CHECK_EQ(rig.services.unknown(), 5u);
}

TEST_CASE(giving_up_before_it_begins) {
    ServiceRig rig;
    CHECK_EQ(rig.services.abort(0), -1);
    CHECK_EQ(rig.services.abort(1), -1);
    const int32_t id = rig.send(kReadDma, {45150, 1, kBuffer, 0});
    CHECK_EQ(rig.services.abort(id + 1), -1);
    CHECK_EQ(rig.services.abort(id), 0);
    CHECK_EQ(rig.services.abort(id), -1);
    rig.work();
    rig.bus.advance(kClock);
    CHECK(rig.disc.asked.empty());
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.check(id), kNothing);
}

TEST_CASE(giving_up_in_the_middle) {
    ServiceRig rig;
    const int32_t id = rig.send(kReadDma, {45150, 20, kBuffer, 0});
    rig.work();
    rig.bus.advance(kSeekTime + 9 * kSectorTime);                  // the first piece is there: eight sectors
    CHECK_EQ(rig.services.abort(id), 0);
    CHECK(rig.unit.state() == system::GdDriveState::paused);
    rig.bus.advance(kClock);
    CHECK(rig.memory(kBufferInside, 8 * 2048) == sectors_of(rig.disc, 45150, 8));
    CHECK(rig.untouched(kBufferInside + 8 * 2048, 12 * 2048));
    CHECK_EQ(rig.bus.raised.size(), size_t(0));
    CHECK_EQ(rig.bus.code_writes.size(), size_t(1));               // what came may have been code
    CHECK(rig.bus.code_writes.front() == std::make_pair(kBufferInside, 8u * 2048));
    // The place is free, whether the program asks how it ended or not.
    const int32_t next = rig.send(kNop);
    CHECK_EQ(next, id + 1);
    CHECK_EQ(rig.check(id), kNothing);
    rig.work();
    CHECK_EQ(rig.check(next), kDone);
}

TEST_CASE(giving_up_a_stream) {
    ServiceRig rig;
    const int32_t id = rig.send(kStreamDma, {45150, 4});
    rig.work();
    CHECK_EQ(rig.services.transfer(id, kBuffer, 2048, true), 0);
    rig.bus.advance(1000);
    CHECK_EQ(rig.services.abort(id), 0);
    rig.bus.advance(kClock);
    CHECK(rig.untouched(kBufferInside, 2048));
    CHECK_EQ(rig.bus.raised.size(), size_t(0));
    CHECK_EQ(rig.services.transfer(id, kBuffer, 2048, true), -1);
    uint32_t left = 1;
    CHECK_EQ(rig.services.check_transfer(id, &left, true), -1);
    CHECK_EQ(rig.check(id), kDone);
}

TEST_CASE(giving_up_too_late) {
    ServiceRig rig;
    const int32_t id = rig.send(kPlayTracks, {3, 3, 0});
    rig.work();                                                    // it has failed
    CHECK_EQ(rig.services.abort(id), 0);
    CHECK_EQ(rig.check(id), kDone);
    CHECK_EQ(rig.check(id), kNothing);
    CHECK_EQ(rig.services.abort(id), -1);
}

TEST_CASE(from_the_start) {
    ServiceRig rig;
    uint32_t mode[4] = {0, 0x1000, 0, 2352};
    CHECK_EQ(rig.services.sector_mode(mode), 0);
    rig.services.pio_callback(0x8C013000, 1);
    CHECK_EQ(rig.run(kPlayTracks, {2, 2, 0}), kDone);
    const int32_t id = rig.send(kReadDma, {45150, 20, kBuffer, 0});
    rig.work();
    rig.services.init();
    CHECK_EQ(rig.check(id), kNothing);
    rig.bus.advance(kClock);
    CHECK_EQ(rig.bus.raised.size(), size_t(0));
    CHECK(rig.untouched(kBufferInside, 20 * 2352));
    mode[0] = 1;
    CHECK_EQ(rig.services.sector_mode(mode), 0);
    CHECK_EQ(mode[1], 0x2000u);
    CHECK_EQ(mode[2], 1024u);
    CHECK_EQ(mode[3], 2048u);
    CHECK(rig.unit.state() == system::GdDriveState::paused);
    // Numbers are not given twice, and nobody is called back any more.
    const int32_t next = rig.send(kStreamPio, {45150, 2});
    CHECK_EQ(next, id + 1);
    rig.work();
    CHECK_EQ(rig.services.transfer(next, kBuffer, 2048, false), 0);
    rig.bus.advance(kClock);
    rig.work();
    CHECK(rig.memory(kBufferInside, 2048) == sectors_of(rig.disc, 45150, 1));
    CHECK(rig.calls.empty());
}

TEST_CASE(another_disc) {
    ServiceRig rig;
    TestDisc other = written_cd();
    rig.drive.close_lid(&other);
    const int32_t id = rig.send(kReadDma, {11852, 1, kBuffer, 0});
    rig.work();
    rig.bus.advance(kSpinUpTime - 1);                              // it is not up to speed
    rig.work();
    CHECK_EQ(rig.check(id), kWorking);
    rig.bus.advance(1);
    rig.work();
    CHECK_EQ(rig.check(id), kFailed);                              // the program hears that things have changed
    CHECK_EQ(rig.words[0], 6u);
    CHECK_EQ(rig.words[1], 0x28u);
    CHECK_EQ(rig.run(kReadDma, {11852, 1, kBuffer, 0}), kDone);    // once
    CHECK(rig.memory(kBufferInside, 2048) == sectors_of(other, 11852, 1));

    // What does not need the disc does not wait for it, and leaves the news to the others.
    rig.drive.close_lid(&rig.disc);
    const int32_t version = rig.send(kVersion, {kBuffer});
    rig.work();
    CHECK_EQ(rig.check(version), kDone);
    CHECK(rig.failed(kToc, {0, kBuffer}, 6, 0x28));

    for (int i = 0; i < 2; ++i) {
        if (i) rig.drive.close_lid(nullptr);
        else rig.drive.open_lid();
        for (uint32_t command : {kCheckLicence, kReadPio, kReadDma, kToc, kPlayTracks, kPlaySectors, kRelease, kInit, kSeek, kStreamDma, kScan, kStop, kSubcode, kSession, kStatus, kStreamPio, kStreamDmaEx, kStreamPioEx})
            CHECK(rig.failed(command, {}, 2, 0x3A));
        for (uint32_t command : {kPause, kAbortDma, kNop, kOpenLid}) CHECK_EQ(rig.run(command), kDone);
    }
}

TEST_CASE(while_it_reads) {
    ServiceRig rig;
    const int32_t id = rig.send(kReadDma, {45150, 20, kBuffer, 0});
    rig.work();
    rig.bus.advance(kSeekTime + 10 * kSectorTime);
    rig.drive.open_lid();
    rig.bus.advance(kSeekTime + 20 * kSectorTime);
    CHECK_EQ(rig.check(id), kFailed);
    CHECK_EQ(rig.words[0], 2u);
    CHECK_EQ(rig.words[1], 0x3Au);
    CHECK_EQ(rig.words[2], 8u * 2048);
    CHECK_EQ(rig.bus.count(kGdDmaDone), 0u);
}

TEST_MAIN_BEGIN
    RUN(a_number_for_each_request);
    RUN(one_at_a_time);
    RUN(other_numbers);
    RUN(commands_that_nobody_knows);
    RUN(giving_up_before_it_begins);
    RUN(giving_up_in_the_middle);
    RUN(giving_up_a_stream);
    RUN(giving_up_too_late);
    RUN(from_the_start);
    RUN(another_disc);
    RUN(while_it_reads);
TEST_MAIN_END
