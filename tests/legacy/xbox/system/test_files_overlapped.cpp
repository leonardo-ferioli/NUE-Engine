// Overlapped requests, which streaming in games is built on: the call returns at once, and the end comes through an event, the file itself, an APC or a completion port.
#include "test_files.hpp"

using namespace files_test;

static const char* const kLevel = "0123456789abcdefghijklmnopqrstuvwxyz";
static uint32_t t_file, t_event, t_block, t_to;

static bool arrived(uint32_t bytes) { return std::string_view(k().ptr<char>(t_to), bytes) == std::string_view(kLevel).substr(0, bytes); }

// ---------------------------------------------------------------------------------------------------- an event that another thread waits on
static uint32_t streaming(X86Context& ctx, uint32_t) {                              // the thread that decodes what was read
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {t_event, 0, 0}), 0u);
    CHECK(c().word(t_block) == 0 && c().word(t_block + 4) == 36 && arrived(36));
    t_trace += 'r';
    return 0;
}
static uint32_t to_an_event(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    t_block = t.block;
    t_file = t.open("D:\\Media\\Level1.bin", kToRead, 0);
    CHECK_EQ(t.call("NtCreateEvent", {t.out, 0, 1, 1}), kStatusSuccess);            // a synchronization event that is set
    t_event = c().word(t.out);
    const uint64_t before = now();
    CHECK_EQ(t.call("NtReadFile", {t_file, t_event, 0, 0, t.block, t_to, 64, t.number(0)}), kStatusPending);
    CHECK(t.information == ~0u && !arrived(1));                                     // nothing yet
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {t_event, 0, in_us(0)})), kStatusTimeout);                     // the request reset it
    t_trace += 'p';
    uint32_t reader = k().objects.open(start<&streaming>(0, 9).kthread);
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {reader, 0, 0})), kStatusSuccess);
    CHECK(now() > before);
    CHECK(traced("pr"));

    // And with somebody who waits before there is a request.
    std::memset(k().ptr<char>(t_to), 0, 64);
    reader = k().objects.open(start<&streaming>(0, 9).kthread);
    sleep_us(ctx, 100);
    t_trace += 'w';
    CHECK_EQ(t.call("NtReadFile", {t_file, t_event, 0, 0, t.block, t_to, 64, t.number(0)}), kStatusPending);
    t_trace += 'p';
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {reader, 0, 0})), kStatusSuccess);
    CHECK(traced("prwpr"));

    // At and behind the end: an error, at once.
    CHECK_EQ(t.call("NtReadFile", {t_file, t_event, 0, 0, t.block, t_to, 64, t.number(36)}), kStatusEndOfFile);
    // An overlapped file has no position of its own.
    CHECK_EQ(t.call("NtReadFile", {t_file, t_event, 0, 0, t.block, t_to, 64, 0}), kStatusInvalidParameter);
    return 0;
}

// ---------------------------------------------------------------------------------------------------- the file itself
static uint32_t to_the_file(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    const uint32_t file = t.open("D:\\Media\\Level1.bin", kToRead, 0);
    // GetOverlappedResult without an event waits on the file.
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, t_to, 10, t.number(0)}), kStatusPending);
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {file, 0, 0})), kStatusSuccess);
    CHECK(k().ptr<IoStatusBlock>(t.block)->Information == 10 && arrived(10));
    // Two at the same time, each with a status block of its own.
    const uint32_t second = c().memory(8), to = c().memory(64);
    *k().ptr<IoStatusBlock>(second) = {kStatusPending, 0};
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, t_to, 36, t.number(0)}), kStatusPending);
    CHECK_EQ(NtStatus(call(ctx, "NtReadFile", {file, 0, 0, 0, second, to, 5, t.number(10)})), kStatusPending);
    while (k().ptr<IoStatusBlock>(t.block)->Status != 0 || k().ptr<IoStatusBlock>(second)->Status != 0) sleep_us(ctx, 100);
    CHECK(arrived(36) && std::string_view(k().ptr<char>(to), 5) == "abcde");

    // Writing: the file has it already, the end is told later. An event of the title's in between.
    t.letter("E:", "\\Device\\Harddisk0\\Partition1");
    const uint32_t out = t.create("E:\\o.bin", kToBoth, kCreate, 0);
    std::memcpy(k().ptr<char>(t_to), "overlapped", 10);
    CHECK_EQ(t.call("NtWriteFile", {out, 0, 0, 0, t.block, t_to, 10, t.number(0)}), kStatusPending);
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {out, 0, 0})), kStatusSuccess);
    CHECK_EQ(k().ptr<IoStatusBlock>(t.block)->Information, 10u);
    t.close(out);
    CHECK(t.contents("E:\\o.bin") == "overlapped");
    return 0;
}
TEST_CASE(events) {
    CHECK_EQ(with_drives<&to_an_event>(), 0);
    CHECK_EQ(with_drives<&to_the_file>(), 0);
}

// ---------------------------------------------------------------------------------------------------- an APC
static void done(X86Context&, uint32_t context, uint32_t block, uint32_t reserved) {        // as ReadFileEx hands it over
    CHECK(context == 0x1234 && block == t_block && reserved == 0 && c().word(block + 4) == 36 && arrived(36));
    t_trace += 'a';
}
// The SDK's routine: it gets a completion routine as the context, and calls it with the error, the count and the OVERLAPPED, which the status block is the beginning of.
static void completed(X86Context&, uint32_t error, uint32_t bytes, uint32_t overlapped) {
    CHECK(error == 0 && bytes == 36 && overlapped == t_block);
    t_trace += 'c';
}
static uint32_t to_an_apc(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    t_block = t.block;
    const uint32_t file = t.open("D:\\Media\\Level1.bin", kToRead, 0);
    // One of the kernel's mode comes as soon as the thread runs with its IRQL at 0.
    CHECK_EQ(t.call("NtReadFile", {file, 0, c().routine<&done>(), 0x1234, t.block, t_to, 64, t.number(0)}), kStatusPending);
    t_trace += 'p';
    sleep_us(ctx, 50'000);
    CHECK(traced("pa"));
    // The one of ReadFileEx waits for an alertable wait.
    const uint32_t dispatcher = c().bridge.exports().address(loader::ordinal_of("NtUserIoApcDispatcher"));
    CHECK_EQ(t.call("NtReadFile", {file, 0, dispatcher, c().routine<&completed>(), t.block, t_to, 64, t.number(0)}), kStatusPending);
    sleep_us(ctx, 50'000);
    CHECK(traced("pa"));
    CHECK_EQ(NtStatus(call(ctx, "KeDelayExecutionThread", {1, 1, in_us(50'000)})), kStatusUserApc);
    CHECK(traced("pac"));
    // With a file that waits for its work itself, too.
    const uint32_t waits = t.open("D:\\Media\\Level1.bin");
    CHECK_EQ(t.call("NtReadFile", {waits, 0, c().routine<&done>(), 0x1234, t.block, t_to, 64, 0}), kStatusSuccess);
    CHECK(traced("paca"));
    // No APC for a request that did not begin.
    CHECK_EQ(t.call("NtReadFile", {file, 0, c().routine<&done>(), 0x1234, t.block, t_to, 64, t.number(100)}), kStatusEndOfFile);
    sleep_us(ctx, 50'000);
    CHECK(traced("paca"));
    return 0;
}
TEST_CASE(procedure_calls) { CHECK_EQ(with_drives<&to_an_apc>(), 0); }

// A user APC that comes while a synchronous file is read: it runs in between when the file was opened for alertable waits, and the read goes on either way.
static void called(X86Context&, uint32_t, uint32_t, uint32_t) { t_trace += 'a'; }
static uint32_t calls(X86Context& ctx, uint32_t thread) { return call(ctx, "NtQueueApcThread", {thread, c().routine<&called>(), 0, 0, 0}); }
static uint32_t in_between(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_stage->disc_file("big.txt", std::string(300'000, 'b'));
    const uint32_t me = k().objects.open(self()), to = c().memory(300'000);
    for (const uint32_t waits : {uint32_t(kSynchronousNonalert), uint32_t(kSynchronousAlert)}) {
        const uint32_t file = t.open("D:\\big.txt", kToRead, waits);
        start<&calls>(me, 8);
        CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, to, 290'000, 0}), kStatusSuccess);
        CHECK(t.information == 290'000 && c().byte(to + 289'999) == 'b');
        t_trace += 'r';
        call(ctx, "KeDelayExecutionThread", {1, 1, in_us(10)});
        t_trace += ' ';
    }
    CHECK(traced("ra ar "));
    return 0;
}
TEST_CASE(alertable_files) { CHECK_EQ(with_drives<&in_between>(), 0); }

// ---------------------------------------------------------------------------------------------------- a completion port
static uint32_t to_a_port(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    const uint32_t file = t.open("D:\\Media\\Level1.bin", kToRead, 0), waits = t.open("D:\\Media\\Level1.bin");
    CHECK_EQ(t.call("NtCreateIoCompletion", {t.out, 0x1F0003, 0, 0}), kStatusSuccess);
    const uint32_t port = c().word(t.out);
    CHECK_EQ(t.set(waits, kFileCompletion, CompletionInformation{port, 7}), kStatusInvalidParameter);                  // only for overlapped work
    CHECK_EQ(t.set(file, kFileCompletion, CompletionInformation{file, 7}), kStatusObjectTypeMismatch);
    CHECK_EQ(t.set(file, kFileCompletion, CompletionInformation{port, 7}), kStatusSuccess);
    CHECK_EQ(t.set(file, kFileCompletion, CompletionInformation{port, 8}), kStatusInvalidParameter);                   // once
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0xCAFE, t.block, t_to, 64, t.number(0)}), kStatusPending);
    const uint32_t words = c().memory(16);
    CHECK_EQ(NtStatus(call(ctx, "NtRemoveIoCompletion", {port, words, words + 4, words + 8, in_us(100'000)})), kStatusSuccess);
    CHECK(c().word(words) == 7 && c().word(words + 4) == 0xCAFE && c().word(words + 8) == 0 && c().word(words + 12) == 36 && arrived(36));
    // Without a context there is no packet, and an APC and a port do not go together.
    CHECK_EQ(t.call("NtReadFile", {file, 0, 0, 0, t.block, t_to, 64, t.number(0)}), kStatusPending);
    CHECK_EQ(NtStatus(call(ctx, "NtRemoveIoCompletion", {port, words, words + 4, words + 8, in_us(100'000)})), kStatusTimeout);
    CHECK_EQ(t.call("NtReadFile", {file, 0, c().routine<&done>(), 1, t.block, t_to, 64, t.number(0)}), kStatusInvalidParameter);
    // The file holds the port.
    CHECK_EQ(t.call("ObReferenceObjectByHandle", {port, k().objects.type_address(ObjectType::IoCompletion), t.out}), kStatusSuccess);
    const uint32_t body = c().word(t.out);
    t.close(port);
    call(ctx, "ObfDereferenceObject", {body});
    CHECK(k().objects.type(body) == ObjectType::IoCompletion);
    t.close(file);
    CHECK(k().objects.type(body) == ObjectType::Any);
    return 0;
}
TEST_CASE(completion_port) { CHECK_EQ(with_drives<&to_a_port>(), 0); }

// ---------------------------------------------------------------------------------------------------- closing, ending, and a run that repeats
static uint32_t leaves(X86Context& ctx, uint32_t) {                                 // it ends while its request is on the way
    CHECK_EQ(NtStatus(call(ctx, "NtReadFile", {t_file, 0, 0, 0, t_block, t_to, 36, date(0)})), kStatusPending);
    return 0;
}
static uint32_t abandoned(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    t_block = t.block;
    t_file = t.open("D:\\Media\\Level1.bin", kToRead, 0);
    const uint32_t thread = k().objects.open(start<&leaves>(0, 9).kthread);
    CHECK_EQ(NtStatus(call(ctx, "NtWaitForSingleObject", {thread, 0, 0})), kStatusSuccess);
    CHECK(c().word(t_block + 4) == 36 && arrived(36));                              // the console waits for the drive before the thread's memory goes
    // A handle that is closed meanwhile: the request holds the file.
    std::memset(k().ptr<char>(t_to), 0, 64);
    CHECK_EQ(t.call("NtReadFile", {t_file, 0, 0, 0, t.block, t_to, 36, t.number(0)}), kStatusPending);
    t.close(t_file);
    sleep_us(ctx, 50'000);
    CHECK(c().word(t_block + 4) == 36 && arrived(36));
    CHECK_EQ(k().ptr<DeviceObject>(k().state<Drives>().volumes[0]->device)->ReferenceCount, 0);
    return 0;
}
TEST_CASE(left_behind) { CHECK_EQ(with_drives<&abandoned>(), 0); }

static uint64_t t_time;
static uint32_t timed(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_to = c().memory(64);
    const uint32_t file = t.open("D:\\Media\\Level1.bin", kToRead, 0);
    const uint64_t before = now();
    t.call("NtReadFile", {file, 0, 0, 0, t.block, t_to, 36, t.number(0)});
    call(ctx, "NtWaitForSingleObject", {file, 0, 0});
    t_time = now() - before;
    return 0;
}
TEST_CASE(the_same_each_time) {
    CHECK_EQ(with_drives<&timed>(), 0);
    const uint64_t first = t_time;
    CHECK(first > 400'000 && first < 2'000'000);                                    // about half a millisecond, for a seek
    CHECK_EQ(with_drives<&timed>(), 0);
    CHECK_EQ(t_time, first);
}

// ---------------------------------------------------------------------------------------------------- with the time of the host, where its I/O threads read
struct Real {
    HostClock clock;
    std::vector<std::string> log;
    Bridge bridge{{.clock = &clock, .log = [this](const std::string& s) { log.push_back(s); std::printf("  log: %s\n", s.c_str()); }}};
    System system{bridge, on_disk()};
};
static Real* t_real;
static uint32_t of(const char* name) { return t_real->bridge.exports().address(loader::ordinal_of(name)); }
static uint32_t really(X86Context& ctx, uint32_t) {
    Kernel& kernel = t_real->system.kernel();
    constexpr uint32_t kChunk = 256 * 1024, kChunks = 8;
    const uint32_t words = kernel.allocate(256), attributes = words, name = words + 16, out = words + 24, offset = words + 32, blocks = words + 64, to = kernel.allocate(kChunk * kChunks);
    const char path[] = "\\Device\\CdRom0\\big.bin";
    const uint32_t characters = kernel.allocate(sizeof(path));
    std::memcpy(kernel.ptr<char>(characters), path, sizeof(path));
    *kernel.ptr<AnsiString>(name) = {uint16_t(sizeof(path) - 1), uint16_t(sizeof(path)), characters};
    *kernel.ptr<ObjectAttributes>(attributes) = {0, name, 0x40};
    CHECK_EQ(x86::call_guest(ctx, of("NtOpenFile"), {out, kToRead, attributes, blocks, kShareAll, 0}), 0u);
    const uint32_t file = *kernel.ptr<uint32_t>(out);
    uint32_t events[kChunks];
    for (uint32_t n = 0; n < kChunks; ++n) {                                        // all at the same time
        CHECK_EQ(x86::call_guest(ctx, of("NtCreateEvent"), {out, 0, 0, 0}), 0u);
        events[n] = *kernel.ptr<uint32_t>(out);
        *kernel.ptr<int64_t>(offset) = int64_t(n) * kChunk;
        CHECK_EQ(NtStatus(x86::call_guest(ctx, of("NtReadFile"), {file, events[n], 0, 0, blocks + 8 * n, to + n * kChunk, kChunk, offset})), kStatusPending);
    }
    for (uint32_t n = 0; n < kChunks; ++n) {
        CHECK_EQ(x86::call_guest(ctx, of("NtWaitForSingleObject"), {events[n], 0, 0}), 0u);
        const IoStatusBlock b = *kernel.ptr<IoStatusBlock>(blocks + 8 * n);
        CHECK(b.Status == 0 && b.Information == kChunk);
    }
    uint32_t wrong = 0;
    for (uint32_t n = 0; n < kChunk * kChunks; ++n) if (*kernel.ptr<uint8_t>(to + n) != uint8_t(n * 7 + (n >> 13))) ++wrong;
    CHECK_EQ(wrong, 0u);
    // And one that nobody waits for: the run ends with it on the way.
    *kernel.ptr<int64_t>(offset) = 0;
    x86::call_guest(ctx, of("NtReadFile"), {file, 0, 0, 0, blocks, to, kChunk, offset});
    return 0;
}
TEST_CASE(by_the_host) {
    xbox_test::Engine engine;
    std::vector<uint8_t> big(256 * 1024 * 8);
    for (uint32_t n = 0; n < big.size(); ++n) big[n] = uint8_t(n * 7 + (n >> 13));
    engine.folder.write("data/big.bin", big);
    Real real;
    t_real = &real;
    int code = -1;
    try { code = real.bridge.run_from(real.bridge.exports().callback(&x86::host_function<&really>, "a routine of the test")); } catch (const std::exception& e) { std::printf("  fault: %s\n", e.what()); }
    CHECK_EQ(code, 0);
    t_real = nullptr;
}

TEST_MAIN_BEGIN
    RUN(events);
    RUN(procedure_calls);
    RUN(alertable_files);
    RUN(completion_port);
    RUN(left_behind);
    RUN(the_same_each_time);
    RUN(by_the_host);
TEST_MAIN_END
