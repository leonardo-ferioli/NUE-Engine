// The title's first thread, and its end (process.hpp).
//
// On the console a program ends with exit(), which its own C library has: its list of functions, then the kernel's _exit. The run-time linker's part of that list, the end
// of the modules, is a function the program gets in rsi when it starts and puts into the list itself. run_exit_handlers is that function here.
#include "images.hpp"

#include "nue_legacy/ps4/bridge/thread.hpp"
#include "threads/last_thread.hpp"

#include "nue/core.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace nue::legacy::ps4 {
namespace {

using process::Image;
using process::Images;

struct Title {
    std::mutex mutex;
    std::condition_variable changed;
    std::function<void(int)> handler;
    std::vector<std::pair<uint64_t, uint64_t>> exit_handlers;           // function, argument
    std::vector<std::string> arguments;
    bool started = false, ending = false, ended = false;                // ending: somebody has said so. ended: whoever had to know has been told, and the process goes on
    std::thread::id by;
    int code = 0;
};
Title& title() { static auto* t = new Title; return *t; }               // threads of the title may outlive main()

// The first who ends the title: true, with the handler to tell.
bool first_to_end(int code, std::function<void(int)>& handler) {
    Title& t = title();
    std::lock_guard lock(t.mutex);
    if (t.ending) return false;
    t.ending = true;
    t.by = std::this_thread::get_id();
    t.code = code;
    handler = t.handler;
    NUE_LOGI("ps4", "the title ends with %d", code);
    return true;
}
void has_ended() {
    Title& t = title();
    { std::lock_guard lock(t.mutex); t.ended = true; }
    t.changed.notify_all();
}

void end_by_itself(X64Context& c, int code) {
    { std::lock_guard lock(title().mutex); if (title().ending) return; }
    run_exit_handlers(c);
    std::function<void(int)> handler;
    if (!first_to_end(code, handler)) return;
    struct Told { ~Told() { has_ended(); } } told;                      // also when the handler leaves with exit_thread
    if (handler) handler(code);
}

// The main thread, from its stack up: the block of arguments, the modules, the program. A function of the host in the shape of a guest one.
void main_thread(X64Context& c) {
    const uint64_t top = c.r[RSP];
    const Image& program = *process::images().program;                  // it does not change once there is one
    std::vector<std::string> arguments;
    { std::lock_guard lock(title().mutex); arguments = title().arguments; }
    const uint64_t block = process::write_entry_block(c, program, arguments);
    std::vector<Image*> order;
    { std::lock_guard lock(process::images().mutex); order = process::start_order(*process::images().program); }
    for (Image* m : order) if (!m->program) process::start_one(c, *m, 0, 0);

    // The program finds the registers empty, not as the modules left them.
    const uint64_t thread_pointer = c.fs_base;
    void* const owner = c.owner;
    x64::reset_context(x64::Abi::SysV, c, block);
    c.fs_base = thread_pointer;
    c.owner = owner;
    x64::apply_mxcsr(c.mxcsr);
    const int32_t code = call_guest<int32_t>(c, program.entry, block, host<&run_exit_handlers>("the end of the modules"));
    end_by_itself(c, code);
    c.r[RSP] = top;
    return_to_guest(c);
}

}  // namespace

bool start_title(const TitleOptions& options) {
    const Image* program = nullptr;
    {
        Images& all = process::images();
        std::lock_guard lock(all.mutex);
        if (all.program && all.program->linked) program = all.program;
    }
    if (!program) { NUE_LOGE("ps4", "there is no program to start: load_module and link_modules come first"); return false; }
    const ProgramParameters p = program_parameters();
    ThreadDesc d;
    d.stack_bytes = p.main_thread_stack ? p.main_thread_stack : options.stack_bytes;
    if (process::entry_block_bytes(*program, options.arguments) > d.stack_bytes / 4) { NUE_LOGE("ps4", "the arguments of the title do not fit on its stack"); return false; }
    Title& t = title();
    {
        std::lock_guard lock(t.mutex);
        if (t.started) { NUE_LOGE("ps4", "the title has been started already"); return false; }
        t.started = true;
        t.arguments = options.arguments;
    }
    const std::string name = !p.main_thread_name.empty() ? p.main_thread_name : !p.process_name.empty() ? p.process_name : std::string("main");
    d.name = name.c_str();
    d.priority = host_priority(p.main_thread_priority);
    static const uint64_t first = x64::add_host(&main_thread, "the start of the title");
    d.entry = first;
    threads::on_last_thread([](X64Context& c) { end_by_itself(c, 0); });
    if (start_thread(d, nullptr, nullptr)) return true;
    NUE_LOGE("ps4", "there is no memory for the title's main thread and its stack of %llu KiB", static_cast<unsigned long long>(d.stack_bytes >> 10));
    std::lock_guard lock(t.mutex);
    t.started = false;
    return false;
}

bool wait_title(uint32_t milliseconds, int* code) {
    Title& t = title();
    std::unique_lock lock(t.mutex);
    const auto over = [&] { return t.ended; };
    if (milliseconds != ~0u) t.changed.wait_for(lock, std::chrono::milliseconds(milliseconds), over);
    else if (t.started || t.ending) t.changed.wait(lock, over);
    if (!t.ended) return false;
    if (code) *code = t.code;
    return true;
}

void set_exit_handler(std::function<void(int)> handler) { std::lock_guard lock(title().mutex); title().handler = std::move(handler); }

void exit_title(int code) {
    Title& t = title();
    std::function<void(int)> handler;
    if (first_to_end(code, handler)) {
        if (handler) try { handler(code); } catch (...) { has_ended(); throw; }
    } else {
        std::unique_lock lock(t.mutex);
        const bool inside = t.by == std::this_thread::get_id() && !t.ended;                 // the handler itself calls this: it wants the process to end
        const Thread* thread = current_thread_or_null();
        if (!inside && thread && thread->host) { lock.unlock(); exit_thread(0); }           // another thread of a title that is ending anyway
        if (!inside) t.changed.wait(lock, [&] { return t.ended; });     // the host's own: it ends the process once the handler has done its work
        code = t.code;
    }
    nue_log_flush();
    std::fflush(nullptr);
    std::_Exit(code);                                                   // other threads of the title are still running: no destructors
}

void add_exit_handler(uint64_t function, uint64_t argument) { std::lock_guard lock(title().mutex); title().exit_handlers.emplace_back(function, argument); }

void run_exit_handlers(X64Context& c) {
    Title& t = title();
    for (;;) {                                                          // one that runs may add others
        std::pair<uint64_t, uint64_t> next;
        {
            std::lock_guard lock(t.mutex);
            if (t.exit_handlers.empty()) break;
            next = t.exit_handlers.back();
            t.exit_handlers.pop_back();
        }
        call_guest(c, next.first, next.second);
    }
    Images& all = process::images();
    for (;;) {
        Image* last = nullptr;
        { std::lock_guard lock(all.mutex); if (!all.started.empty()) last = all.started.back(); }
        if (!last) break;
        process::stop_one(c, *last, 0, 0);
    }
}

}  // namespace nue::legacy::ps4
