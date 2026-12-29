// Who may have a file at the same time: among the handles of a title, and in a SHARE_ACCESS that a driver keeps itself.
#include "test_files.hpp"

using namespace files_test;

struct Case { uint32_t access, share, second_access, second_share; NtStatus expected; };

static uint32_t two_handles(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    t.put("E:\\s.bin", "shared");
    const Case cases[] = {
        {kToRead, kShareRead, kToRead, kShareRead, kStatusSuccess},
        {kToRead, 0, kToRead, kShareRead, kStatusSharingViolation},                 // the first wants to be alone
        {kToRead, kShareRead, kToRead, 0, kStatusSharingViolation},                 // the second does, and is not
        {kToRead, kShareRead, kToWrite, kShareAll, kStatusSharingViolation},
        {kToWrite, kShareRead, kToRead, kShareRead, kStatusSharingViolation},       // a reader has to allow the writer that is there
        {kToWrite, kShareRead, kToRead, kShareRead | kShareWrite, kStatusSuccess},
        {kToWrite, kShareAll, kToWrite, kShareAll, kStatusSuccess},
        {kToRead, kShareRead | kShareWrite, kToDelete, kShareAll, kStatusSharingViolation},
        {kToRead, kShareAll, kToDelete, kShareAll, kStatusSuccess},
        {kReadAttributes | kSynchronize, 0, kToWrite, 0, kStatusSuccess},           // who only looks at it is in nobody's way
        {kToWrite, 0, kReadAttributes | kSynchronize, 0, kStatusSuccess},
        {kToWrite, 0, kReadAttributes | kExecute | kSynchronize, kShareAll, kStatusSharingViolation},
    };
    for (const Case& s : cases) {
        const uint32_t first = t.open("E:\\s.bin", s.access, kSync, s.share);
        CHECK(first != 0);
        const uint32_t second = t.open("E:\\s.bin", s.second_access, kSync, s.second_share);
        if (t.status != s.expected) std::printf("  case %zu\n", size_t(&s - cases));
        CHECK_EQ(t.status, s.expected);
        CHECK_EQ(second != 0, s.expected == kStatusSuccess);
        if (second) t.close(second);
        t.close(first);
    }
    // The handle of a file that nobody shares, twice: the same file object, so nobody asks.
    const uint32_t only = t.open("E:\\s.bin", kToBoth, kSync, 0);
    CHECK_EQ(t.call("NtDuplicateObject", {only, t.out, 0}), kStatusSuccess);
    const uint32_t other = c().word(t.out);
    t.close(only);
    CHECK(!t.open("E:\\s.bin") && t.status == kStatusSharingViolation);
    CHECK_EQ(t.read(other, 6), kStatusSuccess);
    CHECK(t.text(6) == "shared");
    t.close(other);
    const uint32_t again = t.open("E:\\s.bin", kToBoth, kSync, 0);
    CHECK(again != 0);
    return 0;
}
TEST_CASE(among_handles) { CHECK_EQ(with_drives<&two_handles>(), 0); }

TEST_CASE(in_a_record) {
    Console c;
    const uint32_t counts = c.memory(8), a = c.memory(sizeof(FileObject)), b = c.memory(sizeof(FileObject));
    const ShareAccess& s = *c.k.ptr<ShareAccess>(counts);
    std::memset(c.k.ptr<uint8_t>(counts), 0xEE, 7);                                 // the first who opens it fills it
    c.call("IoSetShareAccess", {kReadData, kShareRead, a, counts});
    CHECK(s.OpenCount == 1 && s.Readers == 1 && s.Writers == 0 && s.Deleters == 0 && s.SharedRead == 1 && s.SharedWrite == 0 && s.SharedDelete == 0);
    CHECK_EQ(c.k.ptr<FileObject>(a)->Access, kReadBit | kSharedReadBit);
    CHECK_EQ(NtStatus(c.call("IoCheckShareAccess", {kWriteData, kShareAll, b, counts, 1})), kStatusSharingViolation);
    CHECK_EQ(s.OpenCount, 1);
    CHECK_EQ(c.call("IoCheckShareAccess", {kExecute, kShareRead | kShareDelete, b, counts, 0}), 0u);       // only a question
    CHECK_EQ(s.OpenCount, 1);
    CHECK_EQ(c.call("IoCheckShareAccess", {kExecute, kShareRead | kShareDelete, b, counts, 1}), 0u);
    CHECK(s.OpenCount == 2 && s.Readers == 2 && s.SharedRead == 2 && s.SharedDelete == 1);
    c.call("IoRemoveShareAccess", {a, counts});
    CHECK(s.OpenCount == 1 && s.Readers == 1 && s.SharedRead == 1 && s.SharedDelete == 1);
    c.call("IoRemoveShareAccess", {b, counts});
    CHECK(s.OpenCount == 0 && s.Readers == 0 && s.SharedRead == 0 && s.SharedDelete == 0);
    c.call("IoSetShareAccess", {kReadAttributes | kSynchronize, kShareAll, a, counts});
    CHECK(s.OpenCount == 0 && c.k.ptr<FileObject>(a)->Access == kSynchronizeBit);
}

TEST_MAIN_BEGIN
    RUN(among_handles);
    RUN(in_a_record);
TEST_MAIN_END
