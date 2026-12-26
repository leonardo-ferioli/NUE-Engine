// Host stacks for guest threads. A recompiled function calls others with host calls, so a guest thread that waits in the middle of one needs a host stack of its own. On all four
// consoles exactly one guest thread of a processor runs at a time, and code relies on it: a strand runs until it hands over to another one, by name. Which one is next (priorities, queues,
// coroutines) is the console's kernel's business.
//
// All strands of a machine run on the host thread that called adopt(); they are fibers, not threads.
#pragma once

#include <cstddef>

namespace nue::legacy::mips {

class Strand {
public:
    using Entry = void (*)(void* argument);
    static constexpr size_t kDefaultStack = 1u << 20;              // host bytes. Recompiled code uses the guest's stack for its data, so this only holds return addresses and temporaries

    // Makes the calling host thread the first strand. Null when it already is one.
    static Strand* adopt();
    // A strand that runs entry(argument) the first time somebody switches to it. Null without memory. `entry` must not return: it ends with leave().
    static Strand* create(Entry entry, void* argument, size_t stack_bytes = kDefaultStack);

    static Strand* current();                                      // null on a host thread that adopted nothing
    // Stops the running strand and goes on with `next`. Returns when somebody switches back.
    static void switch_to(Strand* next);
    // The running strand is over: goes on with `next`, which frees it.
    [[noreturn]] static void leave(Strand* next);
    // Frees a strand that does not run. The host frames on its stack are dropped, not unwound: a host function that can wait keeps nothing on its stack that must be destroyed.
    // For the adopted strand: the host thread is an ordinary one again (call it from there, last).
    static void destroy(Strand* strand);

    Strand(const Strand&) = delete;
    Strand& operator=(const Strand&) = delete;
private:
    Strand() = default;
    ~Strand() = default;
    struct Impl;
    friend struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace nue::legacy::mips
