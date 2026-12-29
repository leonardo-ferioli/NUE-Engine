#include "a64/compiled/process.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <exception>
#include <mutex>
#include <thread>

namespace a64_compiled {
using namespace nue::legacy::arm;
namespace {

constexpr uint64_t kPage = 65536, kStack = 1 << 20;
constexpr uint64_t kImports = 0x7E0000000000, kResolver = kImports - 16;            // addresses of host functions: nothing is there, they are only names

void* host(uint64_t address) { return reinterpret_cast<void*>(uintptr_t(address)); }
uint64_t guest(const void* p) { return uint64_t(reinterpret_cast<uintptr_t>(p)); }
uint64_t load(uint64_t address) { uint64_t v; std::memcpy(&v, host(address), 8); return v; }
void store(uint64_t address, uint64_t v) { std::memcpy(host(address), &v, 8); }
uint64_t up(uint64_t v, uint64_t align) { return (v + align - 1) & ~(align - 1); }

[[noreturn]] void stop(A64Context& c, A64Stop why, uint64_t address, uint64_t what) {
    A64Code& code = *static_cast<A64Code*>(c.code);
    char text[64];
    std::snprintf(text, sizeof text, ", %" PRIx64 "\n", what);
    throw Process::Stopped(std::string(a64_stop_name(why)) + " at " + code.describe(address) + text + a64_backtrace(c, 8));
}
// The first word of a descriptor of a thread-local variable (R_AARCH64_TLSDESC): called with the descriptor in x0, gives how far the variable is from tpidr_el0, and leaves
// every other register alone. The compiler counts on that, so this is no function of the calling standard.
void resolve(A64Context& c) { c.x[0] = load(c.x[0] + 8); }

}  // namespace

// tpidr_el0 names 16 bytes that are the system's, and behind them, aligned as they ask, the variables of the module that was there from the start.
Process::Thread::Thread(Process& process) {
    const Library& l = process.library_;
    const uint64_t align = std::max<uint64_t>(l.threads.align, 64), room = up(16, align) + l.threads.size + align;
    stack_.reset(new uint8_t[kStack]());
    block_.reset(new uint8_t[room]());
    a64_clear(c, process.host_, process.code_);
    c.thread = &process;
    c.tpidr = up(guest(block_.get()), align);
    if (l.threads.bytes) std::memcpy(host(c.tpidr + up(16, l.threads.align)), host(process.base_ + l.threads.address), l.threads.bytes);
    c.x[31] = (guest(stack_.get()) + kStack - 64) & ~uint64_t(15);
}

Process::Process(const Library& library, const A64Module& module, const std::map<std::string, A64Function>& imports) : library_(library), host_(a64_default_host()) {
    if (module.code_hash != code_hash(library.program)) throw std::runtime_error("the code is of another program");
    uint64_t end = 0;
    for (const Segment& s : library.program.segments) end = std::max(end, s.address + std::max<uint64_t>(s.size, s.bytes.size()));
    memory_.reset(new uint8_t[end + 2 * kPage]());
    base_ = up(guest(memory_.get()), kPage);
    for (const Segment& s : library.program.segments) if (!s.bytes.empty()) std::memcpy(host(base_ + s.address), s.bytes.data(), s.bytes.size());
    host_.stop = &stop;
    code_.attach(module, base_);
    code_.set(kResolver, &resolve);
    uint64_t next = kImports;
    for (const Import& i : library.program.imports) {
        if (imports_.count(i.name)) continue;
        imports_[i.name] = next;
        code_.name(next, i.name);
        if (const auto f = imports.find(i.name); f != imports.end()) code_.set(next, f->second);
        next += 16;
    }
    relocate();
    first_ = std::make_unique<Thread>(*this);
}

void Process::relocate() {
    const uint64_t variables = up(16, library_.threads.align);
    for (const Relocation& r : library_.relocations) {
        const Symbol* const y = r.symbol ? &library_.symbols[r.symbol] : nullptr;
        const uint64_t value = (y ? y->value : 0) + uint64_t(r.addend), to = base_ + r.at;
        switch (r.type) {
            case RELATIVE: store(to, base_ + uint64_t(r.addend)); break;
            case ABS64: case GLOB_DAT: case JUMP_SLOT: store(to, y && !y->defined ? imports_.at(y->name) : base_ + value); break;
            case TLS_TPREL64: store(to, variables + value); break;
            case TLSDESC: store(to, kResolver); store(to + 8, variables + value); break;
            default: break;                                                         // read_library lets no other one pass
        }
    }
}

uint64_t Process::address(const std::string& function) const {
    const Symbol* const s = library_.find(function);
    if (!s) throw std::runtime_error("the library has no " + function);
    return base_ + s->value;
}
std::string Process::guarded(uint64_t address) {
    try { a64_call(first_->c, address); } catch (const Stopped& s) {
        first_ = std::make_unique<Thread>(*this);                                   // the old one is in the middle of something
        return s.what();
    }
    return "";
}
std::string Process::call(const std::string& function) { return guarded(address(function)); }
std::string Process::construct() {
    for (const uint64_t at : library_.constructors) if (std::string why = guarded(load(base_ + at)); !why.empty()) return why;
    return "";
}

int32_t Process::tell_modules(A64Context& c, uint64_t function, uint64_t user) {
    const uint64_t base = of(c).base_;                                              // where the file's header is, and with it the program headers
    struct { uint64_t base; const char* name; uint64_t headers; uint16_t count; } info = {base, "subjects.so", base + load(base + 32), 0};
    std::memcpy(&info.count, host(base + 56), 2);
    return a64_call<int32_t>(c, function, &info, uint64_t(sizeof info), user);
}

void Process::run_threads(A64Context& c, uint64_t function, uint64_t user, uint32_t count) {
    Process& process = of(c);
    std::exception_ptr failed;
    std::mutex mutex;
    std::vector<std::thread> threads;
    for (uint32_t k = 0; k < count; ++k) threads.emplace_back([&, k] {
        try {
            const auto thread = std::make_unique<Thread>(process);
            a64_call(thread->c, function, user, k);
        } catch (...) {
            const std::lock_guard<std::mutex> lock(mutex);
            failed = std::current_exception();
        }
    });
    for (std::thread& t : threads) t.join();
    if (failed) std::rethrow_exception(failed);
}

}  // namespace a64_compiled
