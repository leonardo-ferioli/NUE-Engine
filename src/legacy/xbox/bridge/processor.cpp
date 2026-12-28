#include "nue_legacy/x86/resume.hpp"
#include "nue_legacy/xbox/bridge/bridge.hpp"

#include <algorithm>
#include <cstring>
#include <thread>

namespace nue::legacy::xbox {
namespace {
constexpr uint64_t kMillisecond = 1'000'000;
constexpr uint64_t kSlice = 20 * kMillisecond;          // how long a thread runs while another of its priority is ready, when no KProcess says it
constexpr int kNoBoostFrom = 14, kRealTime = 16;        // priorities: such a thread is not boosted; such a one may keep the processor (KProcess::DisableQuantum)
constexpr uint32_t kInterruptStack = 64u << 10;
constexpr size_t kHostStack = 8u << 20;                 // address space; pages are used as they are touched
constexpr uint32_t kStorm = 100'000;                    // interrupt routines in a row without the line going down
}  // namespace

Processor::Processor(Bridge& bridge, Clock& clock) : bridge_(bridge), clock_(clock) {
    interrupt_stack_ = bridge.memory().allocate_system(kInterruptStack);
    if (!interrupt_stack_ || !build(idle_)) throw std::runtime_error("xbox: no memory for the processor");
    idle_.priority = -1;
}
Processor::~Processor() {
    for (const auto& t : threads_) if (t->fiber) x86::fiber_destroy(t->fiber);         // a run that never came back
}

Kpcr& Processor::block_of(Thread& t) { return *bridge_.memory().ptr<Kpcr>(t.kpcr); }

// ---------------------------------------------------------------------------------------------------- threads
// From the top of the stack down: the floating-point save area, the TLS bytes, the first frame. fs:[4] is exactly the end of the TLS bytes: compiled code counts back
// from there. The kernel only clears those bytes; the SDK's start routine fills them.
bool Processor::build(Thread& t) {
    Memory& m = bridge_.memory();
    const uint32_t tls = (t.start.tls_bytes + 3) & ~3u;
    t.stack_bytes = std::max((t.start.stack_bytes + tls + kFloatSaveArea + kPage - 1) & ~(kPage - 1), 64u << 10);
    t.stack = m.allocate_system(t.stack_bytes, kPage);
    t.kpcr = m.allocate_system(sizeof(Kpcr));
    t.kthread = m.allocate_system(uint32_t(sizeof(EThread)) + t.start.extension_bytes);
    if (!t.stack || !t.kpcr || !t.kthread) { free_guest_memory(t); return false; }
    const uint32_t top = t.stack + t.stack_bytes, base = top - kFloatSaveArea, tls_data = base - tls;

    Kpcr& k = block_of(t);
    k.ExceptionList = 0xFFFFFFFF;
    k.StackBase = base;
    k.StackLimit = t.stack;
    k.Self = k.SelfPcr = t.kpcr;
    k.Prcb = t.kpcr + uint32_t(offsetof(Kpcr, CurrentThread));
    k.CurrentThread = t.kthread;

    EThread& e = *m.ptr<EThread>(t.kthread);
    e.Tcb.Header.Type = kThreadObject;
    e.Tcb.Header.Size = sizeof(KThread) / 4;
    const auto empty = [&](ListEntry& list) { list.Flink = list.Blink = t.kthread + uint32_t(reinterpret_cast<uint8_t*>(&list) - reinterpret_cast<uint8_t*>(&e)); };
    empty(e.Tcb.Header.WaitListHead);
    empty(e.Tcb.MutantListHead);
    empty(e.Tcb.ApcState.ApcListHead[0]);
    empty(e.Tcb.ApcState.ApcListHead[1]);
    empty(e.IrpList);
    e.Tcb.StackBase = top;
    e.Tcb.StackLimit = t.stack;
    e.Tcb.KernelStack = tls_data;
    e.Tcb.TlsData = tls ? tls_data : 0;
    e.Tcb.Priority = e.Tcb.BasePriority = int8_t(t.priority);
    e.ExitStatus = kStatusPending;
    e.UniqueThread = t.id;
    e.StartAddress = t.start.start_routine;

    x86::x86_init(t.ctx, m.base(), bridge_.functions(), bridge_);
    t.ctx.thread = &t;
    t.ctx.fs_base = t.kpcr;
    t.ctx.esp.u32 = (tls_data & ~15u) - 16;
    static constexpr uint16_t kSelectors[6] = {0x10, 0x08, 0x10, 0x10, 0x20, 0};       // es cs ss ds fs gs
    std::memcpy(t.ctx.seg, kSelectors, sizeof(kSelectors));
    return true;
}
void Processor::free_guest_memory(Thread& t) {
    Memory& m = bridge_.memory();
    for (uint32_t* a : {&t.stack, &t.kpcr, &t.kthread}) { if (*a) m.free_system(*a); *a = 0; }
    x86::x86_forget_setjmps(t.ctx);
}

Thread* Processor::create(const ThreadDesc& desc) {
    auto t = std::make_unique<Thread>();
    t->start = desc;
    t->priority = std::clamp(desc.priority, 0, 31);
    t->id = next_id_;
    if (!build(*t)) return nullptr;
    next_id_ += 4;
    Thread& r = *t;
    threads_.push_back(std::move(t));
    enter(r, Thread::State::Suspended);
    if (on_create) on_create(r);
    if (desc.suspended) bridge_.memory().ptr<KThread>(r.kthread)->SuspendCount = int8_t(++r.suspended);
    if (!r.suspended && r.state == Thread::State::Suspended) put_ready(r, false);
    return &r;
}
void Processor::release(Thread& t) {
    if (t.fiber || t.state != Thread::State::Ended) { t.released = true; return; }      // the main loop does it
    free_guest_memory(t);
    std::erase_if(threads_, [&](const auto& p) { return p.get() == &t; });
}
Thread& Processor::current() { return *current_; }
Thread* Processor::find(uint32_t kthread) {
    for (const auto& t : threads_) if (t->kthread == kthread) return t.get();
    return nullptr;
}

int Processor::highest_ready() const {
    for (int p = 31; p >= 0; --p) if (!ready_[p].empty()) return p;
    return -1;
}
Thread* Processor::take_ready() {
    const int p = highest_ready();
    if (p < 0) return nullptr;
    Thread* t = ready_[p].front();
    ready_[p].pop_front();
    return t;
}
void Processor::enter(Thread& t, Thread::State state) {
    static constexpr uint8_t kSeen[] = {1, 2, 5, 5, 4};     // Ready, Running, Waiting, Terminated: a suspended thread waits for the semaphore of its suspension
    t.state = state;
    bridge_.memory().ptr<KThread>(t.kthread)->State = kSeen[size_t(state)];
}
void Processor::put_ready(Thread& t, bool front) {
    enter(t, Thread::State::Ready);
    std::deque<Thread*>& list = ready_[t.priority];
    if (front) list.push_front(&t); else list.push_back(&t);
}

void Processor::change_priority(Thread& t, int priority) {
    const bool ready = t.state == Thread::State::Ready;
    if (ready) std::erase(ready_[t.priority], &t);
    t.priority = priority;
    if (ready) put_ready(t, false);
    bridge_.memory().ptr<KThread>(t.kthread)->Priority = int8_t(priority);
}
void Processor::set_priority(Thread& t, int priority) {
    t.boost = 0;
    change_priority(t, std::clamp(priority, 0, 31));
    reschedule();
}
void Processor::boost(Thread& t, int increment) {
    if (!boosts || increment <= 0 || t.priority >= kNoBoostFrom || bridge_.memory().ptr<KThread>(t.kthread)->DisableBoost) return;
    const int base = t.priority - t.boost, to = std::min(base + increment, kNoBoostFrom - 1);
    if (to <= t.priority) return;
    t.boost = to - base;
    change_priority(t, to);
}
uint64_t Processor::slice_from_now(Thread& t) {
    const uint64_t now = clock_.now();
    const uint32_t process = bridge_.memory().ptr<KThread>(t.kthread)->ApcState.Process;
    if (!process) return now + kSlice;
    const KProcess& p = *bridge_.memory().ptr<KProcess>(process);
    if (p.DisableQuantum && t.priority >= kRealTime) return kForever;
    return now + std::max(uint64_t(std::max(p.ThreadQuantum, 0)) * kMillisecond / kQuantumPerMillisecond, kMillisecond);
}

uint32_t Processor::suspend(Thread& t) {
    const uint32_t before = t.suspended++;
    bridge_.memory().ptr<KThread>(t.kthread)->SuspendCount = int8_t(t.suspended);
    if (before == 0 && t.state == Thread::State::Ready && takes_apcs(t)) { std::erase(ready_[t.priority], &t); enter(t, Thread::State::Suspended); }
    if (&t == current_) stop_if_suspended();
    return before;
}
void Processor::stop_if_suspended() {
    Thread& t = *current_;
    if (!t.suspended || &t == &idle_ || t.state != Thread::State::Running || interrupts_ || in_later_ || !takes_apcs(t)) return;
    enter(t, Thread::State::Suspended);
    leave(t);
}
uint32_t Processor::resume(Thread& t) {
    const uint32_t before = t.suspended;
    if (before) bridge_.memory().ptr<KThread>(t.kthread)->SuspendCount = int8_t(--t.suspended);
    if (before == 1 && t.state == Thread::State::Suspended) { put_ready(t, false); reschedule(); }
    return before;
}

uint32_t Processor::block(uint64_t until) {
    Thread& t = *current_;
    if (&t == &idle_ || interrupts_ || irql() >= kDispatchLevel) throw x86::GuestFault(t.ctx.eip, "waits in an interrupt routine or at IRQL " + std::to_string(irql()));
    enter(t, Thread::State::Waiting);
    t.wake_value = kWakeTimeout;
    const uint64_t number = until == kForever ? 0 : at(until, [this, &t] { wake(t, kWakeTimeout); });
    struct Cancel { Processor& p; uint64_t n; ~Cancel() { if (n) p.cancel(n); } } cancel_at_end{*this, number};
    leave(t);
    return t.wake_value;
}
void Processor::wake(Thread& t, uint32_t value) {
    if (t.state != Thread::State::Waiting) return;
    t.wake_value = value;
    if (t.suspended && takes_apcs(t)) enter(t, Thread::State::Suspended);
    else put_ready(t, false);
}
// Not in the middle of a function of run_later(): the thread would take the rest of them with it.
bool Processor::may_switch() { return current_ != &idle_ && !interrupts_ && !in_later_ && irql() < kDispatchLevel && current_->state == Thread::State::Running; }
void Processor::reschedule() {
    if (!may_switch() || highest_ready() <= current_->priority) return;
    put_ready(*current_, true);
    leave(*current_);
}
bool Processor::yield() {
    if (!may_switch() || highest_ready() < current_->priority) return false;
    put_ready(*current_, false);
    leave(*current_);
    return true;
}

void Processor::leave(Thread& t) {
    if (t.ending) { enter(t, Thread::State::Running); throw ThreadExit{0}; }
    x86::fiber_switch(t.fiber, main_);
    if (t.ending) throw ThreadExit{0};
}
void Processor::thread_entry(void* thread) {
    Thread& t = *static_cast<Thread*>(thread);
    Processor& p = Bridge::of(t.ctx).processor();
    p.run_thread(t);
    p.enter(t, Thread::State::Ended);
    x86::fiber_switch(t.fiber, p.main_);                                                // never comes back
}
void Processor::run_thread(Thread& t) {
    const auto guarded = [&](const auto& f) {
        try {
            f();
        } catch (const ThreadExit& e) {
            t.exit_status = e.status;
        } catch (const EndOfRun&) {
        } catch (...) {
            fault_ = std::current_exception();
            stopping_ = true;
        }
    };
    const uint32_t first_frame = t.ctx.esp.u32;
    guarded([&] {
        if (t.ending) return;
        const ThreadDesc& s = t.start;
        if (s.system_routine) x86::call_guest(t.ctx, s.system_routine, {s.start_routine, s.start_context});
        else x86::call_guest(t.ctx, s.start_routine, {s.start_context});
    });
    if (stopping_ || t.ending) return;
    // What the kernel does at the end it does on the thread's stack, and it calls routines of the title: from the top again, wherever PsTerminateSystemThread was called.
    t.ctx.esp.u32 = first_frame;
    t.ctx.eflags &= ~uint32_t(x86::X86_DF);
    t.ctx.ftop = 0;
    t.ctx.fempty = 0xFF;
    block_of(t).Irql = kPassiveLevel;
    bridge_.memory().ptr<EThread>(t.kthread)->ExitStatus = t.exit_status;
    bridge_.memory().ptr<KThread>(t.kthread)->HasTerminated = 1;
    guarded([&] { if (on_end) on_end(t); else release(t); });
}

// ---------------------------------------------------------------------------------------------------- interrupts
uint8_t Processor::irql() { return block_of(*current_).Irql; }
uint8_t Processor::raise_irql(uint8_t level) {
    uint8_t& now = block_of(*current_).Irql;
    const uint8_t before = now;
    now = level;
    return before;
}
void Processor::lower_irql(uint8_t level) {
    block_of(*current_).Irql = level;
    if (attention_ || lines_ || !dpcs_.empty() || current_->apc || (clock_.stepped() && next_time_ <= clock_.now())) deliver();
    if (current_->suspended) stop_if_suspended();
    reschedule();
}

void Processor::request_apc(Thread& t) {
    t.apc = true;
    if (&t == current_) t.ctx.pending.store(1);
}
bool Processor::takes_apcs(Thread& t) {
    const KThread& k = *bridge_.memory().ptr<KThread>(t.kthread);
    return block_of(t).Irql < kApcLevel && !k.KernelApcDisable && !k.ApcState.KernelApcInProgress;
}

void Processor::connect(uint32_t line, uint32_t kinterrupt) { connected_[line & 31] = kinterrupt; if (lines_ >> (line & 31) & 1) attention(); }
void Processor::disconnect(uint32_t line) { connected_[line & 31] = 0; }
void Processor::set_line(uint32_t line, bool asserted) {
    const uint32_t bit = 1u << (line & 31);
    const uint32_t before = asserted ? lines_.fetch_or(bit) : lines_.fetch_and(~bit);
    if (asserted && !(before & bit)) attention();
}
bool Processor::queue_dpc(uint32_t kdpc, uint32_t argument1, uint32_t argument2) {
    KDpc& d = *bridge_.memory().ptr<KDpc>(kdpc);
    if (d.Inserted) return false;
    d.Inserted = 1;
    d.SystemArgument1 = argument1;
    d.SystemArgument2 = argument2;
    dpcs_.push_back(kdpc);
    if (!interrupts_ && current_ != &idle_ && irql() < kDispatchLevel) deliver();
    else attention();
    return true;
}
bool Processor::remove_dpc(uint32_t kdpc) {
    KDpc& d = *bridge_.memory().ptr<KDpc>(kdpc);
    if (!d.Inserted) return false;
    d.Inserted = 0;
    std::erase(dpcs_, kdpc);
    return true;
}

// The state of the current thread, for something that comes in between two of its instructions; everything is put back at the end, whatever happened.
struct Processor::Saved {
    Processor& p;
    Thread& thread;
    uint8_t irql;
    uint32_t dpc_active;
    alignas(x86::X86Context) unsigned char bytes[sizeof(x86::X86Context)];

    explicit Saved(Processor& processor) : p(processor), thread(*processor.current_), irql(processor.irql()), dpc_active(processor.block_of(thread).DpcRoutineActive) {
        std::memcpy(bytes, static_cast<const void*>(&thread.ctx), sizeof(bytes));
        thread.ctx.eflags &= ~uint32_t(x86::X86_DF);
        thread.ctx.ftop = 0;
        thread.ctx.fempty = 0xFF;
    }
    ~Saved() {
        x86::SetjmpRecords* const notes = thread.ctx.setjmps;                           // they may have been made in between
        const uint32_t mxcsr = thread.ctx.mxcsr;
        std::memcpy(static_cast<void*>(&thread.ctx), bytes, sizeof(bytes));
        thread.ctx.setjmps = notes;
        if (thread.ctx.mxcsr != mxcsr) x86::x86_host_float(thread.ctx.mxcsr);           // the routine rounded another way, and the host with it
        thread.ctx.pending.store(p.attention_ || p.clock_.stepped() || thread.apc || thread.suspended ? 1u : 0u);
        p.block_of(thread).Irql = irql;
        p.block_of(thread).DpcRoutineActive = dpc_active;
    }
    Saved(const Saved&) = delete;
};

// The routine runs on the interrupted thread's context, as on the console, but on a stack of its own.
void Processor::call_in_interrupt(uint8_t level, bool dpc, uint32_t routine, std::initializer_list<uint32_t> arguments) {
    const Saved saved(*this);
    struct Nested { uint32_t& n; explicit Nested(uint32_t& x) : n(x) { ++n; } ~Nested() { --n; } };
    x86::X86Context& ctx = current_->ctx;
    ctx.esp.u32 = interrupts_ ? (ctx.esp.u32 - 256) & ~15u : interrupt_stack_ + kInterruptStack - 64;
    const Nested nested(interrupts_);
    block_of(*current_).Irql = level;
    if (dpc) block_of(*current_).DpcRoutineActive = 1;
    x86::call_guest(ctx, routine, arguments.begin(), uint32_t(arguments.size()));
}
void Processor::interrupt_current(const std::function<void(x86::X86Context&)>& f) {
    const Saved saved(*this);
    x86::X86Context& ctx = current_->ctx;
    ctx.esp.u32 = (ctx.esp.u32 - 256) & ~15u;
    f(ctx);
}

bool Processor::deliver_one() {
    const uint8_t level = irql();
    if (current_->ctx.eflags & x86::X86_IF) {
        const uint32_t lines = lines_;
        for (uint32_t line = 0; line < 26 && uint32_t(26 - line) > level; ++line) {
            if (!(lines >> line & 1) || !connected_[line]) continue;
            const KInterrupt& i = *bridge_.memory().ptr<KInterrupt>(connected_[line]);
            call_in_interrupt(uint8_t(26 - line), false, i.ServiceRoutine, {connected_[line], i.ServiceContext});
            return true;
        }
    }
    if (level < kDispatchLevel && !dpcs_.empty()) {
        const uint32_t kdpc = dpcs_.front();
        dpcs_.pop_front();
        KDpc& d = *bridge_.memory().ptr<KDpc>(kdpc);
        d.Inserted = 0;                                                                 // the routine may queue it again
        call_in_interrupt(kDispatchLevel, true, d.DeferredRoutine, {kdpc, d.DeferredContext, d.SystemArgument1, d.SystemArgument2});
        return true;
    }
    if (current_->apc && level < kApcLevel && !interrupts_ && !in_later_ && current_->state == Thread::State::Running) {
        current_->apc = false;
        if (on_apc) on_apc(*current_);
        return true;
    }
    return false;
}
void Processor::run_later() {
    if (in_later_) return;
    struct Flag { bool& f; explicit Flag(bool& x) : f(x) { f = true; } ~Flag() { f = false; } } flag(in_later_);
    while (next_time_ <= clock_.now()) {
        std::function<void()> f;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (later_.empty() || later_.begin()->first > clock_.now()) return;
            f = std::move(later_.begin()->second.f);
            later_.erase(later_.begin());
            next_time_ = later_.empty() ? kForever : later_.begin()->first;
        }
        f();
    }
}
void Processor::deliver() {
    attention_ = false;
    run_later();
    for (uint32_t n = 0; !stopping_ && deliver_one(); ++n) {
        if (n > kStorm) throw x86::GuestFault(current_->ctx.eip, "an interrupt line stays asserted (lines " + std::to_string(lines_) + "): its routine does not acknowledge it");
        run_later();
    }
}

void Processor::safe_point(x86::X86Context& ctx) {
    const bool stepped = clock_.stepped();
    if (stepped) clock_.step();
    ctx.pending.store(stepped ? 1u : 0u);
    if (stopping_) throw EndOfRun{};
    if (&ctx != &current_->ctx) return;
    if (attention_ || next_time_ <= clock_.now() || lines_ || !dpcs_.empty() || current_->apc) deliver();
    if (current_->suspended) stop_if_suspended();
    if (clock_.now() >= slice_end_ && may_switch()) {
        if (current_->boost) { --current_->boost; change_priority(*current_, current_->priority - 1); }
        slice_end_ = slice_from_now(*current_);
        yield();
    }
    reschedule();
}

// ---------------------------------------------------------------------------------------------------- time, and other host threads
void Processor::attention() {
    attention_ = true;
    if (x86::X86Context* c = active_) c->pending.store(1);
    { std::lock_guard<std::mutex> lock(mutex_); }
    changed_.notify_all();
}
uint64_t Processor::at(uint64_t time, std::function<void()> f) {
    uint64_t number;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        number = next_number_++;
        later_.emplace(time, Later{number, std::move(f)});
        next_time_ = later_.begin()->first;
    }
    if (time <= clock_.now()) attention(); else changed_.notify_all();
    return number;
}
void Processor::cancel(uint64_t number) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::erase_if(later_, [&](const auto& l) { return l.second.number == number; });
    next_time_ = later_.empty() ? kForever : later_.begin()->first;
}
// A thread that computes does not look at the clock: this one asks it to when the time of something has come.
void Processor::ticker() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (running_) {
        const uint64_t until = std::min(next_time_.load(), slice_end_.load());
        if (until > clock_.now()) { clock_.wait(lock, changed_, until); continue; }
        lock.unlock();
        attention_ = true;
        if (x86::X86Context* c = active_) c->pending.store(1);
        std::this_thread::sleep_for(std::chrono::microseconds(500));
        lock.lock();
    }
}

// ---------------------------------------------------------------------------------------------------- running
void Processor::set_active(Thread& t) {
    current_ = &t;
    active_ = &t.ctx;
    if (attention_ || clock_.stepped() || t.apc || t.suspended) t.ctx.pending.store(1);
}
void Processor::main_loop() {
    unsigned quiet = 0;
    while (!stopping_) {
        set_active(idle_);
        slice_end_ = kForever;
        deliver();
        if (stopping_) break;
        if (Thread* t = take_ready()) {
            quiet = 0;
            if (!t->fiber && !(t->fiber = x86::fiber_create(kHostStack, &thread_entry, t))) throw std::runtime_error("xbox: no memory for a thread's stack");
            enter(*t, Thread::State::Running);
            ++bridge_.memory().ptr<KThread>(t->kthread)->ContextSwitches;
            slice_end_ = slice_from_now(*t);
            set_active(*t);
            x86::fiber_switch(main_, t->fiber);
            set_active(idle_);
            if (t->state == Thread::State::Ended) {
                x86::fiber_destroy(t->fiber);
                t->fiber = nullptr;
                if (t->released) release(*t);
            }
            continue;
        }
        bool alive = false;
        for (const auto& t : threads_) alive |= t->state != Thread::State::Ended;
        if (!alive) break;                                                              // the last thread ended, and the title with it
        std::unique_lock<std::mutex> lock(mutex_);
        const uint64_t until = next_time_;
        if (attention_) continue;
        clock_.wait(lock, changed_, until);
        if (until == kForever && clock_.stepped() && !attention_ && ++quiet > 3) throw std::runtime_error("xbox: every thread waits, and nothing is left that could wake one");
    }
}
// Threads that began and did not end have host frames with objects: they go through them once more.
void Processor::unwind_threads() {
    for (;;) {                                                                          // what goes with those frames may forget other threads: from the beginning each time
        const auto next = std::find_if(threads_.begin(), threads_.end(), [](const auto& p) { return p->fiber != nullptr; });
        if (next == threads_.end()) break;
        Thread& t = **next;
        t.ending = true;
        enter(t, Thread::State::Running);
        set_active(t);
        x86::fiber_switch(main_, t.fiber);
        x86::fiber_destroy(t.fiber);
        t.fiber = nullptr;
    }
    set_active(idle_);
}
int Processor::run() {
    main_ = x86::fiber_from_thread();
    if (!main_) throw std::runtime_error("xbox: this thread cannot run fibers");
    stopping_ = false;
    exit_code_ = 0;
    fault_ = nullptr;
    { std::lock_guard<std::mutex> lock(mutex_); running_ = true; }
    std::thread tick;
    if (!clock_.stepped()) tick = std::thread([this] { ticker(); });
    try {
        main_loop();
    } catch (const EndOfRun&) {
    } catch (const ThreadExit&) {
    } catch (...) {
        fault_ = std::current_exception();
    }
    stopping_ = true;
    unwind_threads();
    active_ = nullptr;
    { std::lock_guard<std::mutex> lock(mutex_); running_ = false; }
    changed_.notify_all();
    if (tick.joinable()) tick.join();
    for (std::deque<Thread*>& list : ready_) list.clear();
    x86::fiber_end_thread(main_);
    main_ = nullptr;
    if (fault_) std::rethrow_exception(std::exchange(fault_, nullptr));
    return exit_code_;
}
void Processor::stop(int code) {
    exit_code_ = code;
    stopping_ = true;
    attention();
}
void Processor::end_run(int code) {
    exit_code_ = code;
    stopping_ = true;
    throw EndOfRun{};
}

}  // namespace nue::legacy::xbox
