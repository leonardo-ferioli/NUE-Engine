// Starting a thread of the title.
#include "threads/attributes.hpp"
#include "threads/functions.hpp"
#include "threads/life.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::threads {
namespace {

// The first function of a thread, in the shape of a guest one: what the title gave to pthread_create runs inside it, so that what a thread owes at its end is
// still done in guest code, on its own stack.
void first_function(X64Context& c) {
    Pthread& t = self();
    checkpoint(t);                                          // created suspended: it stays here
    const uint64_t result = call_guest<uint64_t>(c, t.entry, t.argument);
    last_duties(c, t);
    c.r[RAX] = result;
    return_to_guest(c);
}
void begin(Thread& thread) {                                // on the creator's thread
    Pthread& t = *static_cast<Pthread*>(thread.owner);
    has_begun(t, thread);
    std::lock_guard lock(t.mutex);
    host_scheduling(t);
}
void end(Thread& thread, uint64_t result) { has_ended(*static_cast<Pthread*>(thread.owner), result); }

}  // namespace

int32_t pthread_create_name_np(uint64_t* thread, const uint64_t* attr, uint64_t entry, uint64_t argument, const char* name) {
    if (!thread || !entry) return kEINVAL;
    Attributes a;
    a.renew();
    if (attr) {
        const Attributes* const given = attributes_of(attr);
        if (!given) return kEINVAL;
        a = *given;
    }
    Pthread& creator = self();
    checkpoint(creator);
    static std::atomic<uint32_t> unnamed{0};

    Pthread& t = new_pthread();
    t.name = name ? std::string(name) : "Thread" + std::to_string(++unnamed);
    t.entry = entry;
    t.argument = argument;
    t.started_here = true;
    t.inherit = a.inherit;
    const bool same = a.inherit == kInheritSched;
    t.priority = same ? creator.priority : a.priority;
    t.policy = same ? creator.policy : a.policy;
    t.scope = same ? creator.scope : a.scope;
    t.affinity = a.has_affinity && cores_of(a.affinity) ? cores_of(a.affinity) : creator.affinity;
    t.titles_stack = a.stack != 0;
    t.guard_bytes = a.stack ? 0 : a.guard_bytes;
    t.detached = a.detached;
    t.references = a.detached ? 1 : 2;
    t.suspended = a.suspended;
    if (a.suspended) t.attention = 1;
    announce(t);
    shared(thread).store(t.handle(), std::memory_order_release);        // there before the new thread runs, which may look at it

    static const uint64_t first = x64::add_host(&first_function, "the start of a thread");
    ThreadDesc d;
    d.name = t.name.c_str();
    d.entry = first;
    d.stack_bytes = a.stack_bytes;
    d.stack = object_at<void>(a.stack);
    d.priority = host_priority(t.priority);
    d.owner = &t;
    if (start_thread(d, &begin, &end)) return 0;
    shared(thread).store(0, std::memory_order_release);
    t.references = 1;
    release(t);
    return kEAGAIN;
}
int32_t pthread_create(uint64_t* thread, const uint64_t* attr, uint64_t entry, uint64_t argument) {
    return pthread_create_name_np(thread, attr, entry, argument, nullptr);
}

}  // namespace nue::legacy::ps4::system::threads
