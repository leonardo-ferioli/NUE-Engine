// Requests as drivers have them: IRPs that are built, handed over, passed on, kept for later and completed; device objects; and one request after the other.
#include "test_files.hpp"
#include "io/irps.hpp"

using namespace files_test;

static uint32_t t_device, t_driver, t_routine;

// A driver of the title, with the same routine for every kind of request unless the test says otherwise.
static uint32_t driver(uint32_t routine) {
    const uint32_t at = c().memory(sizeof(DriverObject));
    for (uint32_t& r : k().ptr<DriverObject>(at)->MajorFunction) r = routine;
    return at;
}
static uint32_t device(X86Context& ctx, uint32_t driver_object, uint32_t name = 0, uint32_t extension = 0) {
    const uint32_t out = c().memory(4);
    CHECK_EQ(call(ctx, "IoCreateDevice", {driver_object, extension, name, 0x22, 0, out}), 0u);
    return c().word(out);
}
static Irp& irp_at(uint32_t irp) { return *k().ptr<Irp>(irp); }
static IoStatusBlock& block_at(uint32_t at) { return *k().ptr<IoStatusBlock>(at); }
static NtStatus end(X86Context& ctx, uint32_t irp, NtStatus status, uint32_t information) {        // what a driver does when it is done
    irp_at(irp).IoStatus = {status, information};
    call(ctx, "IofCompleteRequest", {irp, 0});
    return status;
}

// ---------------------------------------------------------------------------------------------------- the kernel's own driver
static uint32_t asks_the_disk(X86Context& ctx, uint32_t) {
    Title t(ctx);
    CHECK_EQ(t.call("ObReferenceObjectByName", {c().ansi("\\Device\\Harddisk0\\Partition0"), 0, c().variable("IoDeviceObjectType"), 0, t.out}), kStatusSuccess);
    const uint32_t disk = c().word(t.out), event = threads_test::event(ctx, 0);
    CHECK(k().ptr<DeviceObject>(disk)->Type == kIoDevice && k().ptr<DeviceObject>(disk)->DeviceType == kDeviceDisk && k().ptr<DeviceObject>(disk)->SectorSize == 512);
    std::memset(k().ptr<char>(t.buffer), 'i', 1024);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorWrite, disk, t.buffer, 1024, t.number(4096)}), kStatusSuccess);
    std::memset(k().ptr<char>(t.buffer), 0, 1024);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, disk, t.buffer, 512, t.number(4608)}), kStatusSuccess);
    CHECK(t.text(1024) == std::string(512, 'i') + std::string(512, '\0'));
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, disk, t.buffer, 100, t.number(0)}), kStatusInvalidParameter);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, disk, 0x90000000, 512, t.number(0)}), kStatusAccessViolation);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorFlush, disk, 0, 0, 0}), kStatusSuccess);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorCleanup, disk, 0, 0, 0}), kStatusInvalidDeviceRequest);
    CHECK_EQ(t.call("IoSynchronousDeviceIoControlRequest", {kDiskGetGeometry, disk, 0, 0, t.buffer, 24, t.out, 0}), kStatusSuccess);
    CHECK(c().word(t.out) == 24 && k().ptr<Geometry>(t.buffer)->BytesPerSector == 512);
    CHECK_EQ(t.call("IoSynchronousDeviceIoControlRequest", {kDiskGetGeometry, disk, 0, 0, t.buffer, 24, 0, 1}), kStatusInvalidDeviceRequest);      // the internal kind

    // Built and handed over by the caller: the event and the status block say how it ended.
    const uint32_t block = c().memory(8);
    uint32_t irp = call(ctx, "IoBuildSynchronousFsdRequest", {kMajorRead, disk, t.buffer, 512, t.number(4096), event, block});
    CHECK(irp_at(irp).Type == kIoIrp && irp_at(irp).StackCount == 1 && irp_at(irp).CurrentLocation == 2 && irp_at(irp).Thread == self());
    CHECK_EQ(k().ptr<ListEntry>(self() + uint32_t(offsetof(EThread, IrpList)))->Flink, irp + uint32_t(offsetof(Irp, ThreadListEntry)));
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {disk, irp})), kStatusSuccess);
    CHECK(block_at(block).Status == 0 && block_at(block).Information == 512 && state(event) == 1 && t.text(1) == "i");
    CHECK_EQ(k().ptr<ListEntry>(self() + uint32_t(offsetof(EThread, IrpList)))->Flink, self() + uint32_t(offsetof(EThread, IrpList)));      // it is gone from its thread
    call(ctx, "KeResetEvent", {event});
    block_at(block) = {NtStatus(0xDEAD), 0xDEAD};
    irp = call(ctx, "IoBuildDeviceIoControlRequest", {kDiskGetPartition, disk, 0, 0, t.buffer, 32, 0, event, block});
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {disk, irp})), kStatusSuccess);
    CHECK(block_at(block).Information == 32 && state(event) == 1 && k().ptr<PartitionInformation>(t.buffer)->PartitionNumber == 0);
    // One that fails at once: the caller has the status, and nothing else is told.
    call(ctx, "KeResetEvent", {event});
    block_at(block) = {NtStatus(0xDEAD), 0xDEAD};
    irp = call(ctx, "IoBuildDeviceIoControlRequest", {0x24ABC, disk, 0, 0, 0, 0, 0, event, block});
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {disk, irp})), kStatusInvalidDeviceRequest);
    CHECK(block_at(block).Information == 0xDEAD && state(event) == 0);

    // The device of a volume with files: a dismount ends what is open on it.
    const uint32_t file = t.create("\\Device\\Harddisk0\\Partition5\\f", kToBoth, kCreate);
    CHECK_EQ(t.write(file, "text"), kStatusSuccess);
    CHECK_EQ(t.call("ObReferenceObjectByName", {c().ansi("\\Device\\Harddisk0\\Partition5"), 0, 0, 0, t.out}), kStatusSuccess);
    CHECK_EQ(t.call("IoDismountVolume", {c().word(t.out)}), kStatusSuccess);
    CHECK_EQ(t.read(file, 4, 0), kStatusVolumeDismounted);
    t.close(file);
    CHECK(t.contents("\\Device\\Harddisk0\\Partition5\\f") == "text");
    return 0;
}
TEST_CASE(the_disk) { CHECK_EQ(with_drives<&asks_the_disk>(), 0); }

// ---------------------------------------------------------------------------------------------------- device objects
static void own_delete(X86Context& ctx, uint32_t object) { t_trace += 'x'; call(ctx, "ObfDereferenceObject", {object}); }
static NtStatus own_dismount(X86Context&, uint32_t) { t_trace += 'v'; return kStatusAccessDenied; }
static uint32_t makes_devices(X86Context& ctx, uint32_t) {
    Title t(ctx);
    const uint32_t name = c().ansi("\\Device\\Own"), d = driver(0);
    CHECK_EQ(t.call("IoCreateDevice", {d, 24, name, 0x22, 1, t.out}), kStatusSuccess);
    const uint32_t own = c().word(t.out);
    const DeviceObject& o = *k().ptr<DeviceObject>(own);
    CHECK(o.Type == kIoDevice && o.DriverObject == d && o.DeviceType == 0x22 && o.StackSize == 1 && o.MountedOrSelfDevice == own && o.DeviceExtension == own + 72 && o.Size == 72 + 24);
    CHECK_EQ(o.Flags, kInitializing | kHasName | kExclusive);
    CHECK_EQ(t.call("IoCreateDevice", {d, 0, name, 0x22, 0, t.out}), kStatusObjectNameCollision);
    CHECK_EQ(t.call("ObReferenceObjectByName", {name, 0, c().variable("IoDeviceObjectType"), 0, t.out}), kStatusSuccess);
    call(ctx, "ObfDereferenceObject", {own});
    // Files on it would go through its driver, which this kernel does not do.
    CHECK(!t.open("\\Device\\Own\\file") && t.status == kStatusNoSuchDevice);

    // Its routines are asked with whatever kind of request; it has none.
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, own, t.buffer, 1, 0}), kStatusNoSuchDevice);
    CHECK(c().said("for a device without a driver"));
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorShutdown, device(ctx, 0), 0, 0, 0}), kStatusNoSuchDevice);
    const uint32_t refuses = device(ctx, driver(c().bridge.exports().address(loader::ordinal_of("IoInvalidDeviceRequest"))));
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, refuses, t.buffer, 1, 0}), kStatusInvalidDeviceRequest);

    CHECK_EQ(t.call("IoDismountVolume", {own}), kStatusSuccess);                    // its driver mounts nothing
    k().ptr<DriverObject>(d)->DismountVolume = c().routine<&own_dismount>();
    CHECK_EQ(t.call("IoDismountVolume", {own}), kStatusAccessDenied);
    k().ptr<DriverObject>(d)->DeleteDevice = c().routine<&own_delete>();
    call(ctx, "IoDeleteDevice", {own});
    CHECK(traced("vx"));
    CHECK(k().objects.type(own) == ObjectType::Any);
    CHECK_EQ(t.call("ObReferenceObjectByName", {name, 0, 0, 0, t.out}), kStatusObjectNameNotFound);
    call(ctx, "IoDeleteDevice", {refuses});
    CHECK(k().objects.type(refuses) == ObjectType::Any);
    return 0;
}
TEST_CASE(device_objects) { CHECK_EQ(with_drives<&makes_devices>(), 0); }

// ---------------------------------------------------------------------------------------------------- one driver above another
static NtStatus t_answer;
static NtStatus lower(X86Context& ctx, uint32_t, uint32_t irp) {
    CHECK_EQ(location(k(), irp).DeviceObject, t_device);
    t_trace += 'l';
    return end(ctx, irp, t_answer, 5);
}
static NtStatus came_back(X86Context&, uint32_t from, uint32_t irp, uint32_t context) {
    CHECK(from == context && irp_at(irp).IoStatus.Information == 5);
    t_trace += 'u';
    return kStatusSuccess;
}
static NtStatus upper(X86Context& ctx, uint32_t own, uint32_t irp) {                // copies what it was asked and wants to hear of the end
    t_trace += 'U';
    StackLocation& next = next_location(k(), irp);
    next = location(k(), irp);
    next.CompletionRoutine = c().routine<&came_back>();
    next.Context = own;
    next.Control = kOnSuccess;
    return NtStatus(call(ctx, "IofCallDriver", {t_device, irp}));
}
static NtStatus mine_again(X86Context&, uint32_t from, uint32_t, uint32_t context) {
    CHECK(from == 0 && context == 0x77);
    t_trace += 'm';
    return kStatusMoreProcessingRequired;
}
static uint32_t two_drivers(X86Context& ctx, uint32_t) {
    t_device = device(ctx, driver(c().routine<&lower>()));
    const uint32_t top = device(ctx, driver(c().routine<&upper>()));
    k().ptr<DeviceObject>(top)->StackSize = 2;
    const uint32_t irp = call(ctx, "IoAllocateIrp", {2});
    const auto asks = [&](uint8_t when) {
        StackLocation& first = next_location(k(), irp);
        first = {};
        first.MajorFunction = kMajorRead;
        first.CompletionRoutine = c().routine<&mine_again>();
        first.Context = 0x77;
        first.Control = when;
        const NtStatus status = NtStatus(call(ctx, "IofCallDriver", {top, irp}));
        call(ctx, "IoInitializeIrp", {irp, uint32_t(sizeof(Irp) + 2 * sizeof(StackLocation)), 2});
        return status;
    };
    t_answer = kStatusSuccess;
    CHECK_EQ(asks(kOnSuccess | kOnError), kStatusSuccess);
    CHECK(traced("Ulum"));
    t_answer = kStatusIoDeviceError;                                                // the upper one asked for good ends only
    CHECK_EQ(asks(kOnSuccess | kOnError), kStatusIoDeviceError);
    CHECK(traced("UlumUlm"));
    CHECK(irp_at(irp).CurrentLocation == 3 && irp_at(irp).StackCount == 2 && irp_at(irp).Type == kIoIrp);
    call(ctx, "IoFreeIrp", {irp});
    return 0;
}
TEST_CASE(layers) { CHECK_EQ(with_drives<&two_drivers>(), 0); }

// ---------------------------------------------------------------------------------------------------- requests that take time
static NtStatus keeps(X86Context& ctx, uint32_t own, uint32_t irp) {
    StackLocation& l = location(k(), irp);
    l.Control |= kLocationPending;                                                  // IoMarkIrpPending
    const uint32_t key = l.Parameters[2] ? date(l.Parameters[2]) : 0;
    call(ctx, "IoStartPacket", {own, irp, key});
    return kStatusPending;
}
static void starts(X86Context&, uint32_t own, uint32_t irp) {
    CHECK(k().ptr<DeviceObject>(own)->CurrentIrp == irp && cpu().irql() == kDispatchLevel);
    t_trace += char('0' + location(k(), irp).Parameters[0]);
}
static uint32_t one_ends(X86Context& ctx, const char* next, uint32_t key = 0) {
    const uint32_t irp = k().ptr<DeviceObject>(t_device)->CurrentIrp;
    end(ctx, irp, kStatusSuccess, 10 + location(k(), irp).Parameters[0]);
    call(ctx, "KfRaiseIrql", {kDispatchLevel});
    if (key) call(ctx, next, {t_device, key});
    else call(ctx, next, {t_device});
    call(ctx, "KfLowerIrql", {0});
    return 0;
}
static uint32_t ends_one_later(X86Context& ctx, uint32_t) { t_trace += 'e'; return one_ends(ctx, "IoStartNextPacket"); }
static void hears(X86Context&, uint32_t context, uint32_t status_block, uint32_t reserved) {
    CHECK(context == 0x99 && reserved == 0 && block_at(status_block).Information == 11);
    t_trace += 'a';
}
static uint32_t packets(X86Context& ctx, uint32_t) {
    Title t(ctx);
    t_driver = driver(c().routine<&keeps>());
    k().ptr<DriverObject>(t_driver)->StartIo = c().routine<&starts>();
    t_device = device(ctx, t_driver);
    struct { uint32_t event, block, irp; } r[4];
    const auto ask = [&](uint32_t n, int64_t key = 0) {
        r[n] = {event(ctx, 0), c().memory(8), 0};
        r[n].irp = call(ctx, "IoBuildSynchronousFsdRequest", {kMajorRead, t_device, t.buffer, n, t.number(key), r[n].event, r[n].block});
        CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {t_device, r[n].irp})), kStatusPending);
    };
    for (uint32_t n = 1; n <= 3; ++n) ask(n);
    CHECK(traced("1"));                                                             // the others wait in the device's queue
    CHECK(state(r[1].event) == 0 && k().ptr<DeviceObject>(t_device)->DeviceQueue.Busy == 1);
    one_ends(ctx, "IoStartNextPacket");
    CHECK(traced("12") && state(r[1].event) == 1 && block_at(r[1].block).Information == 11 && state(r[2].event) == 0);
    one_ends(ctx, "IoStartNextPacket");
    one_ends(ctx, "IoStartNextPacket");
    CHECK(traced("123") && state(r[3].event) == 1 && block_at(r[3].block).Information == 13);
    CHECK(k().ptr<DeviceObject>(t_device)->CurrentIrp == 0 && k().ptr<DeviceObject>(t_device)->DeviceQueue.Busy == 0);

    // By their place on the disk: the next one from 20 on, then from the beginning again.
    t_trace.clear();
    ask(1, 50);
    ask(2, 30);
    ask(3, 10);
    one_ends(ctx, "IoStartNextPacketByKey", 20);
    one_ends(ctx, "IoStartNextPacketByKey", 40);
    CHECK(traced("123"));
    one_ends(ctx, "IoStartNextPacketByKey", 40);

    // Whoever waits for it: another thread ends it.
    t_trace.clear();
    start<&ends_one_later>(0, 7);
    CHECK_EQ(t.call("IoSynchronousFsdRequest", {kMajorRead, t_device, t.buffer, 1, 0}), kStatusSuccess);
    t_trace += 'w';
    CHECK(traced("1ew"));
    start<&ends_one_later>(0, 7);
    CHECK_EQ(t.call("IoSynchronousDeviceIoControlRequest", {0x1234, t_device, 0, 0, t.buffer, 2, t.out, 0}), kStatusSuccess);
    CHECK_EQ(c().word(t.out), 12u);

    // And with an APC, in the thread that asked.
    sleep_us(ctx, 1000);
    t_trace.clear();
    const uint32_t block = c().memory(8), irp = call(ctx, "IoBuildSynchronousFsdRequest", {kMajorRead, t_device, t.buffer, 1, 0, 0, block});
    irp_at(irp).UserApcRoutine = c().routine<&hears>();
    irp_at(irp).UserApcContext = 0x99;
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {t_device, irp})), kStatusPending);
    start<&ends_one_later>(0, 7);
    CHECK(traced("1"));
    sleep_us(ctx, 1000);
    CHECK(traced("1ea"));
    return 0;
}
TEST_CASE(one_after_the_other) { CHECK_EQ(with_drives<&packets>(), 0); }

// ---------------------------------------------------------------------------------------------------- by hand, and what goes wrong
static NtStatus freed_by(X86Context& ctx, uint32_t, uint32_t irp, uint32_t) {
    CHECK_EQ(irp_at(irp).IoStatus.Information, 512u);
    call(ctx, "IoFreeIrp", {irp});
    t_trace += 'f';
    return kStatusMoreProcessingRequired;
}
static uint32_t by_hand(X86Context& ctx, uint32_t) {
    Title t(ctx);
    CHECK_EQ(t.call("ObReferenceObjectByName", {c().ansi("\\Device\\Harddisk0\\Partition0"), 0, 0, 0, t.out}), kStatusSuccess);
    const uint32_t disk = c().word(t.out);
    // An asynchronous one is in no thread's list and ends in its routine.
    uint32_t irp = call(ctx, "IoBuildAsynchronousFsdRequest", {kMajorRead, disk, t.buffer, 512, t.number(0), 0});
    CHECK_EQ(irp_at(irp).ThreadListEntry.Flink, irp + uint32_t(offsetof(Irp, ThreadListEntry)));
    StackLocation& l = next_location(k(), irp);
    CHECK(l.MajorFunction == kMajorRead && l.Parameters[0] == 512);
    l.CompletionRoutine = c().routine<&freed_by>();
    l.Control = kOnSuccess | kOnError | kOnCancel;
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {disk, irp})), kStatusSuccess);
    CHECK(traced("f"));

    // In a list by hand
    irp = call(ctx, "IoAllocateIrp", {1});
    irp_at(irp).Thread = self();
    call(ctx, "IoQueueThreadIrp", {irp});
    CHECK_EQ(k().ptr<ListEntry>(self() + uint32_t(offsetof(EThread, IrpList)))->Flink, irp + uint32_t(offsetof(Irp, ThreadListEntry)));

    // The one who asked keeps it when it defers the end; the mark of IoMarkIrpMustComplete is said.
    t_device = device(ctx, driver(c().routine<&lower>()));
    t_answer = kStatusSuccess;
    irp_at(irp).Flags = kIrpDeferCompletion;
    next_location(k(), irp).MajorFunction = kMajorRead;
    irp_at(irp).CurrentStackLocation -= uint32_t(sizeof(StackLocation));
    call(ctx, "IoMarkIrpMustComplete", {irp});
    CHECK(location(k(), irp).Control & kLocationMustComplete);
    irp_at(irp).CurrentStackLocation += uint32_t(sizeof(StackLocation));
    CHECK_EQ(NtStatus(call(ctx, "IofCallDriver", {t_device, irp})), kStatusSuccess);
    CHECK(c().said("IoMarkIrpMustComplete"));
    CHECK(irp_at(irp).IoStatus.Information == 5 && irp_at(irp).CurrentLocation == 3);
    t_routine = irp;
    end(ctx, irp, kStatusSuccess, 0);                                               // a second time: the console stops
    return 0;
}
TEST_CASE(completed_twice) {
    t_trace.clear();
    Stage stage;
    t_stage = &stage;
    CHECK_EQ(stage.console.run<&by_hand>(), -1);
    CHECK(stage.console.fault.find("bug check 00000044") != std::string::npos);
    CHECK(stage.console.fault.find(Kernel::hex(t_routine)) != std::string::npos);
    t_stage = nullptr;
}

static NtStatus passes_on(X86Context& ctx, uint32_t own, uint32_t irp) { return NtStatus(call(ctx, "IofCallDriver", {own, irp})); }          // and has no location for it
static uint32_t too_deep(X86Context& ctx, uint32_t) {
    t_device = device(ctx, driver(c().routine<&passes_on>()));
    return call(ctx, "IoSynchronousFsdRequest", {kMajorFlush, t_device, 0, 0, 0});
}
TEST_CASE(no_location_left) {
    Running console;
    CHECK_EQ(console.run<&too_deep>(), -1);
    CHECK(console.fault.find("bug check 00000035") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(the_disk);
    RUN(device_objects);
    RUN(layers);
    RUN(one_after_the_other);
    RUN(completed_twice);
    RUN(no_location_left);
TEST_MAIN_END
