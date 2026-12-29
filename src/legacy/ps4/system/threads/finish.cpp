// The end of a thread: pthread_exit, and what runs before a thread is gone.
#include "threads/functions.hpp"
#include "threads/life.hpp"

namespace nue::legacy::ps4::system::threads {

void last_duties(X64Context& c, Pthread& t) {
    t.exiting = true;                                       // from here on no cancellation
    while (!t.cleanup.empty()) {
        const auto [routine, argument] = t.cleanup.back();
        t.cleanup.pop_back();
        call_guest(c, routine, argument);
    }
    run_thread_destructors(c);
    run_key_destructors(c, t);
}

// The frames between here and the thread's first function are left as they are: destructors of C++ objects of the title do not run, as on the console, where
// this is a jump.
void leave(X64Context& c, Pthread& t, uint64_t result) {
    if (t.exiting) x64::fatal("ps4: thread \"%s\" has called pthread_exit from a cleanup handler or a destructor of its end", t.name.c_str());
    last_duties(c, t);
    if (!t.started_here) has_ended(t, result);              // the bridge does not say it for those
    exit_thread(result);
}

void pthread_exit(X64Context& c, uint64_t result) {
    Pthread& t = self();
    checkpoint(t);
    leave(c, t, result);
}

void cleanup_push(uint64_t routine, uint64_t argument) { self().cleanup.emplace_back(routine, argument); }
void cleanup_push_imp(uint64_t routine, uint64_t argument, void*) { cleanup_push(routine, argument); }       // `info` is room for the console's own list
void cleanup_pop(X64Context& c, int32_t execute) {
    Pthread& t = self();
    if (t.cleanup.empty()) return;
    const auto [routine, argument] = t.cleanup.back();
    t.cleanup.pop_back();
    if (execute) call_guest(c, routine, argument);
}

}  // namespace nue::legacy::ps4::system::threads
