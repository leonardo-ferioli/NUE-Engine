// Waits that do not have to wait: what each type of object does to its state when a wait takes it.
#include "kernel.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::system;

TEST_CASE(taken_at_once) {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    System system{bridge};
    Kernel& k = system.kernel();
    const auto object = [&](uint8_t type, int32_t state, uint32_t bytes) {
        const uint32_t at = k.allocate(bytes);
        *k.ptr<DispatcherHeader>(at) = {type, 0, uint8_t(bytes / 4), 0, state, {at + 8, at + 8}};
        return at;
    };
    const int64_t none = 0;
    const uint32_t manual = object(kNotificationEvent, 1, sizeof(KEvent)), automatic = object(kSynchronizationEvent, 1, sizeof(KEvent));
    CHECK_EQ(k.dispatcher.wait(manual, false, &none), kStatusSuccess);
    CHECK_EQ(k.dispatcher.wait(manual, false, &none), kStatusSuccess);
    CHECK_EQ(k.dispatcher.wait(automatic, false, &none), kStatusSuccess);
    CHECK_EQ(k.dispatcher.wait(automatic, false, &none), kStatusTimeout);
    CHECK_EQ(k.dispatcher.set_event(automatic), 0);
    CHECK_EQ(k.dispatcher.set_event(automatic), 1);
    CHECK_EQ(k.dispatcher.reset_event(automatic), 1);

    const uint32_t semaphore = object(kSemaphoreObject, 1, sizeof(KSemaphore));
    k.ptr<KSemaphore>(semaphore)->Limit = 2;
    int32_t before = 0;
    CHECK_EQ(k.dispatcher.release_semaphore(semaphore, 2, &before), kStatusSemaphoreLimit);
    CHECK_EQ(k.dispatcher.release_semaphore(semaphore, 1, &before), kStatusSuccess);
    CHECK_EQ(before, 1);
    const uint32_t both[] = {automatic, semaphore};
    CHECK_EQ(k.dispatcher.wait(both, true, false, &none), kStatusTimeout);
    CHECK_EQ(k.ptr<DispatcherHeader>(semaphore)->SignalState, 2);                   // all or none
    CHECK_EQ(k.dispatcher.wait(both, false, false, &none), NtStatus(1));
    CHECK_EQ(k.ptr<DispatcherHeader>(semaphore)->SignalState, 1);

    const uint32_t mutant = object(kMutantObject, 1, sizeof(KMutant));
    CHECK_EQ(k.dispatcher.wait(mutant, false, &none), kStatusSuccess);
    CHECK_EQ(k.dispatcher.wait(mutant, false, &none), kStatusSuccess);              // its owner takes it again
    CHECK_EQ(k.dispatcher.release_mutant(mutant, false), kStatusSuccess);
    CHECK_EQ(k.dispatcher.release_mutant(mutant, false), kStatusSuccess);
    CHECK_EQ(k.ptr<DispatcherHeader>(mutant)->SignalState, 1);
}

TEST_MAIN_BEGIN
    RUN(taken_at_once);
TEST_MAIN_END
