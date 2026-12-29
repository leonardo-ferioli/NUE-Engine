// Reading and writing on synchronous files: places, ends, the rules of unbuffered ones, and pages all over the memory.
#include "test_files.hpp"

using namespace files_test;

static uint32_t places(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const uint32_t file = t.create("E:\\p.bin", kToBoth, kCreate);
    const auto position = [&] { return t.query<int64_t>(file, kFilePosition); };
    CHECK_EQ(t.write(file, "abcdef"), kStatusSuccess);
    CHECK_EQ(t.write(file, "ghi"), kStatusSuccess);                                 // goes on where the last one ended
    CHECK_EQ(position(), 9);
    CHECK_EQ(t.write(file, "XY", 1), kStatusSuccess);                               // a place of its own moves the position too
    CHECK_EQ(position(), 3);
    CHECK_EQ(t.write(file, "end", -1), kStatusSuccess);                             // -1: behind the last byte
    CHECK_EQ(position(), 12);
    CHECK_EQ(t.read(file, 4096, 0), kStatusSuccess);
    CHECK_EQ(t.information, 12u);
    CHECK(t.text(12) == "aXYdefghiend");
    CHECK_EQ(t.read(file, 16), kStatusEndOfFile);
    CHECK_EQ(t.information, ~0u);
    CHECK_EQ(t.read(file, 3, 9), kStatusSuccess);
    CHECK(t.text(3) == "end");
    CHECK_EQ(t.set(file, kFilePosition, int64_t(2)), kStatusSuccess);
    CHECK_EQ(t.read(file, 2), kStatusSuccess);
    CHECK(t.text(2) == "Yd" && position() == 4);
    CHECK_EQ(t.read(file, 0), kStatusSuccess);
    CHECK_EQ(t.information, 0u);
    CHECK_EQ(t.read(file, 4, -5), kStatusInvalidParameter);
    CHECK_EQ(t.set(file, kFilePosition, int64_t(-1)), kStatusInvalidParameter);
    // Past the end: the gap is zeros.
    CHECK_EQ(t.write(file, "!", 15), kStatusSuccess);
    CHECK_EQ(t.read(file, 16, 0), kStatusSuccess);
    CHECK(t.text(16) == std::string("aXYdefghiend\0\0\0!", 16));
    // A buffer where no memory is
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, 0x90000000, 4, t.number(0)}), kStatusAccessViolation);
    CHECK_EQ(t.call("NtReadFile", {0x7770, 0, 0, 0, t.block, t.buffer, 4, 0}), kStatusInvalidHandle);
    CHECK_EQ(t.call("NtReadFile", {file, 0xFFFFFFFE, 0, 0, t.block, t.buffer, 4, 0}), kStatusObjectTypeMismatch);       // a thread is no event
    t.close(file);

    // Only appending: every write goes to the end.
    const uint32_t log = t.create("E:\\p.bin", kAppendData | kSynchronize, kOpen);
    CHECK_EQ(t.write(log, "+1", 0), kStatusSuccess);
    CHECK_EQ(t.write(log, "+2"), kStatusSuccess);
    CHECK_EQ(t.read(log, 4, 0), kStatusAccessDenied);
    t.close(log);
    CHECK(t.contents("E:\\p.bin").substr(15) == "!+1+2");
    CHECK_EQ(t.write(t.open("E:\\p.bin"), "x"), kStatusAccessDenied);
    return 0;
}
TEST_CASE(where_it_goes) { CHECK_EQ(with_drives<&places>(), 0); }

static uint32_t unbuffered(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    uint32_t file = t.create("E:\\u.bin", kToBoth, kCreate, kSync | kNoBuffering);
    const std::string sector(512, 's');
    CHECK_EQ(t.write(file, sector + sector, 0), kStatusSuccess);
    CHECK_EQ(t.write(file, "abc", 0), kStatusInvalidParameter);
    CHECK_EQ(t.write(file, sector, 100), kStatusInvalidParameter);
    CHECK_EQ(t.set(file, kFileEndOfFile, int64_t(700)), kStatusSuccess);            // a file may end anywhere
    CHECK_EQ(t.read(file, 1024, 0), kStatusSuccess);
    CHECK_EQ(t.information, 700u);
    CHECK_EQ(t.read(file, 512, 512), kStatusSuccess);
    CHECK_EQ(t.information, 188u);
    CHECK_EQ(t.read(file, 512, 1024), kStatusEndOfFile);
    CHECK_EQ(t.set(file, kFilePosition, int64_t(100)), kStatusInvalidParameter);
    CHECK_EQ(t.query<uint32_t>(file, kFileMode), kNoBuffering | kSynchronousNonalert);
    t.close(file);
    // The disc has larger sectors.
    file = t.open("D:\\Media\\Level1.bin", kToRead, kSync | kNoBuffering);
    CHECK_EQ(t.read(file, 512, 0), kStatusInvalidParameter);
    CHECK_EQ(t.read(file, 2048, 0), kStatusSuccess);
    CHECK_EQ(t.information, 36u);
    return 0;
}
TEST_CASE(whole_sectors) { CHECK_EQ(with_drives<&unbuffered>(), 0); }

static uint32_t pages(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const uint32_t memory = c().memory(5 * 4096), first = (memory + 4095) & ~4095u, segments = c().memory(16);
    for (uint32_t n = 0; n < 4 * 4096; ++n) c().byte(first + n) = uint8_t('a' + n / 4096);
    const auto at = [&](uint32_t n) -> uint32_t& { return c().word(segments + 4 * n); };
    at(0) = first + 2 * 4096;
    at(1) = first;
    at(2) = first + 3 * 4096;
    uint32_t file = t.create("E:\\g.bin", kToBoth, kCreate, kSync | kNoBuffering);
    CHECK_EQ(t.call("NtWriteFileGather", {file, 0, 0, 0, t.block, segments, 2 * 4096 + 512, t.number(0)}), kStatusSuccess);
    CHECK_EQ(t.information, 2u * 4096 + 512);
    const std::string all = t.contents("E:\\g.bin");
    CHECK(all == std::string(4096, 'c') + std::string(4096, 'a') + std::string(512, 'd'));
    // Back into other pages, and the last one only as far as the file goes
    for (uint32_t n = 0; n < 4 * 4096; ++n) c().byte(first + n) = '.';
    at(0) = first;
    at(1) = first + 3 * 4096;
    at(2) = first + 4096;
    CHECK_EQ(t.call("NtReadFileScatter", {file, 0, 0, 0, t.block, segments, 3 * 4096, t.number(0)}), kStatusSuccess);
    CHECK_EQ(t.information, 2u * 4096 + 512);
    CHECK(c().byte(first) == 'c' && c().byte(first + 4095) == 'c' && c().byte(first + 3 * 4096) == 'a' && c().byte(first + 4096) == 'd' && c().byte(first + 4096 + 511) == 'd');
    CHECK(c().byte(first + 4096 + 512) == '.' && c().byte(first + 2 * 4096) == '.');
    CHECK_EQ(t.call("NtReadFileScatter", {file, 0, 0, 0, t.block, segments, 100, t.number(0)}), kStatusInvalidParameter);
    t.close(file);
    file = t.open("E:\\g.bin", kToRead);
    CHECK_EQ(t.call("NtReadFileScatter", {file, 0, 0, 0, t.block, segments, 4096, t.number(0)}), kStatusInvalidParameter);          // buffered files have no pages
    CHECK_EQ(t.call("NtWriteFileGather", {0x7770, 0, 0, 0, t.block, segments, 4096, t.number(0)}), kStatusInvalidHandle);
    return 0;
}
TEST_CASE(scatter_and_gather) { CHECK_EQ(with_drives<&pages>(), 0); }

// A long read lets others run meanwhile, a short one does not; both give the same.
static uint32_t meanwhile(X86Context&, uint32_t) { t_trace += 'o'; return 0; }
static uint32_t long_and_short(X86Context& ctx, uint32_t) {
    Title t(ctx);
    std::string big;
    for (uint32_t n = 0; big.size() < 300'000; ++n) big += std::to_string(n) + ',';
    t_stage->disc_file("big.txt", big);
    const uint32_t file = t.open("D:\\big.txt"), to = c().memory(300'000);
    start<&meanwhile>(0, 8);
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, to, 1000, 0}), kStatusSuccess);
    t_trace += 's';
    CHECK(std::string_view(k().ptr<char>(to), 1000) == std::string_view(big).substr(0, 1000));
    const uint64_t before = now();
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, to, 290'000, 0}), kStatusSuccess);
    t_trace += 'l';
    CHECK(t.information == 290'000 && now() > before);
    CHECK(std::string_view(k().ptr<char>(to), 290'000) == std::string_view(big).substr(1000, 290'000));
    CHECK_EQ(t.query<int64_t>(file, kFilePosition), 291'000);
    return 0;
}
TEST_CASE(others_run) {
    CHECK_EQ(with_drives<&long_and_short>(), 0);
    CHECK(traced("sol"));
}

// What was written is there for whoever opens the file on the host, and for the title the next time.
static uint32_t flushes(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const uint32_t file = t.create("E:\\Kept.sav", kToWrite, kCreate);
    CHECK_EQ(t.write(file, "progress"), kStatusSuccess);
    CHECK_EQ(t.call("NtFlushBuffersFile", {file, t.block}), kStatusSuccess);
    const std::vector<uint8_t> there = xbox_test::load("user:xbox/Partition1/Kept.sav");
    CHECK(std::string(there.begin(), there.end()) == "progress");
    CHECK_EQ(t.call("NtFlushBuffersFile", {t.open("D:\\default.xbe"), t.block}), kStatusAccessDenied);
    return 0;
}
TEST_CASE(on_the_host) { CHECK_EQ(with_drives<&flushes>(), 0); }

TEST_MAIN_BEGIN
    RUN(where_it_goes);
    RUN(whole_sectors);
    RUN(scatter_and_gather);
    RUN(others_run);
    RUN(on_the_host);
TEST_MAIN_END
