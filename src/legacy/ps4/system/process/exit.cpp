// exit, _exit, abort, atexit and the list behind them.
#include "process/exit.hpp"
#include "process/functions.hpp"

#include "nue_legacy/ps4/bridge/process.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system::process {
namespace {

struct Handler { uint64_t function, argument, owner; bool done; };
struct Handlers { std::mutex mutex; std::vector<Handler> list; };
Handlers& handlers() { static auto* h = new Handlers; return *h; }

void run(X64Context& c, size_t number) {
    Handlers& all = handlers();
    Handler h;
    {
        std::lock_guard lock(all.mutex);
        if (number >= all.list.size() || all.list[number].done) return;
        all.list[number].done = true;
        h = all.list[number];
    }
    call_guest(c, h.function, h.argument);
}
void run_one(X64Context& c, uint64_t number) { run(c, size_t(number)); }

std::string caller(X64Context& c) {
    char place[128];
    return x64::describe(x64_load_plain<uint64_t>(c.r[RSP]), place, sizeof place);
}

}  // namespace

// The bridge has the list that decides the order, together with the ends of the modules. It gets a function of ours for each, so that one that ran with its module does not run again.
void add_at_exit(uint64_t function, uint64_t argument, uint64_t owner) {
    Handlers& all = handlers();
    size_t number = 0;
    {
        std::lock_guard lock(all.mutex);
        number = all.list.size();
        all.list.push_back({function, argument, owner, false});
    }
    add_exit_handler(host<&run_one>("a function given to atexit"), number);
}

void finish_handlers(X64Context& c, uint64_t owner) {
    Handlers& all = handlers();
    size_t number = 0;
    { std::lock_guard lock(all.mutex); number = all.list.size(); }
    while (number-- > 0) {
        bool wanted = false;
        { std::lock_guard lock(all.mutex); wanted = !owner || all.list[number].owner == owner; }
        if (wanted) run(c, number);
    }
}

void exit_with_handlers(X64Context& c, int32_t code) {
    run_exit_handlers(c);
    exit_title(code);
}

void title_exit(X64Context& c, int32_t code) { exit_with_handlers(c, code); }
void title_exit_now(int32_t code) { exit_title(code); }
void title_abort(X64Context& c) { x64::fatal("the title gives up: abort, called from %s", caller(c).c_str()); }

int32_t title_atexit(uint64_t function) {
    if (!function) return posix_error(kEINVAL);
    add_at_exit(function, 0, 0);
    return 0;
}
int32_t cxa_atexit(uint64_t function, uint64_t argument, uint64_t owner) {
    if (!function) return -1;
    add_at_exit(function, argument, owner);
    return 0;
}
void cxa_finalize(X64Context& c, uint64_t owner) { finish_handlers(c, owner); }

}  // namespace nue::legacy::ps4::system::process
