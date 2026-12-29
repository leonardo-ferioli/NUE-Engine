// The other half of Microsoft's exceptions (unwind_msvc.hpp): RaiseException, and the __try blocks that __C_specific_handler serves. Such a function has a
// list of places; for each the filter of an __except and the address of its block, or the block of a __finally.
#include "unwind_msvc.hpp"

#include <algorithm>
#include <atomic>

namespace nue::legacy::x64::msvc {

// What a filter gets from GetExceptionInformation, as winnt.h has it. A filter reads it; what it writes there is not looked at again.
struct alignas(16) Seh {
    struct Record { uint32_t code, flags; uint64_t inner, address; uint32_t count, unused; uint64_t words[15]; } record{};
    struct alignas(16) Context {
        uint64_t homes[6];
        uint32_t flags, mxcsr;
        uint16_t segments[6];                        // cs ds es fs gs ss
        uint32_t eflags;
        uint64_t debug[6], registers[16], pc;
        struct alignas(16) Save {                    // as fxsave
            uint16_t fcw, fsw;
            uint8_t tags, unused;
            uint16_t opcode;
            uint64_t instruction, data;
            uint32_t mxcsr, mxcsr_mask;
            uint64_t st[8][2], x[16][2];
            uint8_t rest[96];
        } save;
        uint64_t vectors[26][2], vector_control, debug_control, last_branch[4];
    } context{};
    struct { uint64_t record, context; } pointers{};
};
static_assert(sizeof(Seh::Record) == 152 && sizeof(Seh::Context) == 1232);
static_assert(offsetof(Seh::Context, mxcsr) == 0x34 && offsetof(Seh::Context, registers) == 0x78 && offsetof(Seh::Context, pc) == 0xF8);
static_assert(offsetof(Seh::Context, save) == 0x100 && offsetof(Seh::Context::Save, x) == 0xA0 && offsetof(Seh::Context, vectors) == 0x300);

namespace {

struct Scope { uint32_t begin, end, handler, target; };      // target 0: a __finally, and the handler its block. Handler 1: an __except that takes everything
constexpr uint32_t kEverything = 1;
std::atomic<uint64_t> g_raised{uint64_t(1) << 63};           // apart from the numbers of C++ exceptions

uint32_t scope_count(const Function& f) { return load<uint32_t>(f.image.base + f.data); }
Scope scope_at(const Function& f, uint32_t i) { return load<Scope>(f.image.base + f.data + 4 + uint64_t(i) * sizeof(Scope)); }

std::shared_ptr<Seh> describe(const X64Context& c, const Flight& f) {
    auto seh = std::make_shared<Seh>();
    const Registers& r = f.walk.registers();
    seh->record = {f.what.code, f.what.flags, 0, f.what.address, f.what.count, 0, {}};
    std::copy(std::begin(f.what.words), std::end(f.what.words), seh->record.words);
    Seh::Context& to = seh->context;
    to.flags = 0x10000B;                                     // the control, integer and floating-point parts are filled in
    to.mxcsr = to.save.mxcsr = c.mxcsr;
    to.save.mxcsr_mask = 0xFFFF;
    to.save.fcw = c.fcw;
    to.segments[0] = 0x33;
    to.segments[5] = 0x2B;
    to.eflags = 0x202;
    std::copy(std::begin(r.r), std::end(r.r), to.registers);
    to.pc = r.pc;
    for (int i = 0; i < 16; ++i) { to.save.x[i][0] = r.x[i][0]; to.save.x[i][1] = r.x[i][1]; }
    seh->pointers = {reinterpret_cast<uint64_t>(&seh->record), reinterpret_cast<uint64_t>(&seh->context)};
    return seh;
}

}  // namespace

bool sound_scopes(const Function& f) {
    const uint32_t count = scope_count(f);
    if (!f.image.has(uint64_t(f.data) + 4, uint64_t(count) * sizeof(Scope))) return false;
    const auto inside = [&](uint32_t rva) { RuntimeFunction piece; return entry_at(f.image, rva, piece) && start_of(f.image, piece) == f.start; };
    for (uint32_t i = 0; i < count; ++i) {
        const Scope s = scope_at(f, i);
        if (s.begin > s.end || !inside(s.begin) || (s.target && !inside(s.target))) return false;
        if (!(s.handler == kEverything && s.target) && (s.handler < kFirstSection || !f.image.has(s.handler))) return false;
    }
    return true;
}

Answer scopes_take(X64Context& c, Flight& f, const Walk& at) {
    const Function& function = at.function();
    const uint64_t image = function.image.base;
    for (uint32_t i = at.progress() ? at.progress()->scope : 0, count = scope_count(function); i < count; ++i) {
        const Scope s = scope_at(function, i);
        if (!s.target || function.place < s.begin || function.place >= s.end) continue;
        int32_t answer = 1;
        if (s.handler != kEverything) {
            if (!f.seh) f.seh = describe(c, f);
            Call call(c, Call::Kind::Filter);                // an exception that leaves the filter goes on from where this one was thrown
            call.back = &f.walk.registers();
            const uint64_t pointers = reinterpret_cast<uint64_t>(&f.seh->pointers);
            answer = int32_t(uint32_t(run_block(call, at.registers(), f.low, image + s.handler, {pointers, function.establisher})));
        }
        if (answer < 0) {
            if (f.what.flags & 1) nobody(c, f, "a filter wants the program to go on where this was thrown, and it cannot");
            return Answer::GoOn;
        }
        if (answer == 0) continue;
        f.except = true;
        f.scope = i;
        f.target = image + s.target;
        return Answer::Yes;
    }
    return Answer::No;
}

void leave_scopes(X64Context& c, Flight& f, uint32_t before) {
    const Function& function = f.walk.function();
    const uint32_t count = std::min(before, scope_count(function));
    for (uint32_t i = f.walk.progress() ? f.walk.progress()->scope : 0; i < count; ++i) {
        const Scope s = scope_at(function, i);
        if (s.target || function.place < s.begin || function.place >= s.end) continue;
        Progress rest;
        rest.scope = i + 1;
        Call call(c, Call::Kind::Finally);
        call.back = &f.walk.registers();
        call.progress = &rest;
        run_block(call, f.walk.registers(), f.low, function.image.base + s.handler, {1, function.establisher});      // 1: AbnormalTermination()
    }
}

}  // namespace nue::legacy::x64::msvc

using namespace nue::legacy::x64;

void x64_raise(X64Context& c, uint32_t code, uint32_t flags, uint32_t count, const uint64_t* arguments) {
    auto f = std::make_unique<msvc::Flight>(c);
    msvc::Thrown& e = f->what;
    e.address = f->walk.registers().pc;
    const char* why = nullptr;
    if (code == 0xE06D7363 && count >= 3 && arguments[0] - 0x19930520 <= 2) {                  // how a runtime library that is linked into the title throws
        why = arguments[1] || arguments[2] ? msvc::describe_cxx(c, e, arguments[1], arguments[2]) : msvc::describe_again(c, e);
    } else {
        e.code = code;
        e.flags = flags & 1;
        e.id = ++msvc::g_raised;
        e.count = arguments ? std::min(count, 15u) : 0;
        std::copy(arguments, arguments + e.count, e.words);
    }
    if (why) msvc::nobody(c, *f, why);
    const X64Context before = c;
    msvc::dispatch(c, std::move(f));
    c = before;                                              // a filter said that the program goes on: RaiseException returns
}
