// Writes the title of this test: eboot.bin, a program inside a SELF, and helper.prx, a shared object as a plain ELF. The code is x86-64 as compilers and the
// linker of the console write it, out of the integer and control instructions. Nothing beside the files speaks of it: the recompiler finds the functions by
// their unwind data, and the linker's stubs, which have none, by the calls.
//
//   make_first <folder>
#include "results.hpp"
#include "support/assembler.hpp"
#include "support/image_writer.hpp"

#include <fstream>
#include <string>

using namespace nue::x64test;
using namespace nue::ps4test;
using namespace first_title;

static const Operand rax = gpr(64, 0), rcx = gpr(64, 1), rdx = gpr(64, 2), rbx = gpr(64, 3), rsp = gpr(64, 4);
static const Operand rsi = gpr(64, 6), rdi = gpr(64, 7), r12 = gpr(64, 12);
static const Operand eax = gpr(32, 0), ecx = gpr(32, 1), esi = gpr(32, 6), edi = gpr(32, 7);
static constexpr unsigned kRbx = 3, kR12 = 12;

static Operand there(unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RIP, 0x100); }       // memory of the image; Code::to says where

// A function: its instructions, what the image writer has to fill in, and what the unwind data says about its stack.
struct Code {
    Assembler a;
    FunctionOptions options;

    void op(ZydisMnemonic mnemonic, std::initializer_list<Operand> operands = {}) { a.op(mnemonic, operands); }
    // The distance in the instruction written last leads to `target`; `after`: bytes of an immediate behind the distance.
    void to(uint64_t target, size_t after = 0) { options.reaches.push_back({a.bytes.size() - 4 - after, target, after}); }
    void load(const Operand& into, unsigned bytes, uint64_t from) { op(ZYDIS_MNEMONIC_MOV, {into, there(bytes)}); to(from); }
    void address(const Operand& into, uint64_t of) { op(ZYDIS_MNEMONIC_LEA, {into, there(8)}); to(of); }
    void call_through(uint64_t slot) { op(ZYDIS_MNEMONIC_CALL, {there(8)}); to(slot); }
    void call(uint64_t function) { a.byte(0xE8); a.value<int32_t>(0); to(function); }
    void thread_pointer() { a.raw({0x64, 0x48, 0x8B, 0x04, 0x25, 0, 0, 0, 0}); }              // mov rax, fs:0

    // The registers saved here have the same number in the unwind data as in the instructions: rbx and r8 to r15 do.
    void push(unsigned number) {
        op(ZYDIS_MNEMONIC_PUSH, {gpr(64, number)});
        moved(8);
        append(options.cfi, Bytes{uint8_t(0x80 | number), uint8_t(frame_ / 8)});
    }
    void room(unsigned bytes) { op(ZYDIS_MNEMONIC_SUB, {rsp, imm(bytes)}); moved(bytes); }

    uint64_t into(ImageWriter& w, const char* name) { return w.function(name, a.finish(), options); }

private:
    void moved(unsigned bytes) {                                          // from here on the frame of the caller is further above the stack pointer
        frame_ += bytes;
        append(options.cfi, Bytes{uint8_t(0x40 | (a.bytes.size() - told_)), 0x0E, uint8_t(frame_)});
        told_ = a.bytes.size();
    }
    size_t told_ = 0;
    unsigned frame_ = 8;
};

// What the linker puts between a direct call and an import: jmp [slot].
static uint64_t stub(ImageWriter& w, const char* name, uint64_t slot) {
    Code c;
    c.a.raw({0xFF, 0x25});
    c.a.value<int32_t>(0);
    c.to(slot);
    c.options.unwind = false;
    return c.into(w, name);
}

static Bytes make_helper() {
    ImageWriter w(ImageKind::SharedObject, "helper");
    const uint64_t thread_address = stub(w, "stub of __tls_get_addr", w.import("libkernel", "libkernel", "__tls_get_addr"));
    const uint64_t started = w.data(uint32_t(0));
    Bytes initial;
    append(initial, kHelperCalls);
    append(initial, uint32_t(0));
    append(initial, kHelperLarge);
    w.thread_storage(initial, 24, 16);
    const uint64_t calls = w.thread_index(0);                             // {module, 0}, for __tls_get_addr
    const uint64_t large = w.relro(uint64_t(0));                          // how far `large` is from the thread pointer: the loader writes it, a negative number
    w.relocation(Rel::ThreadOffset64, large, 0, 8);
    {
        Code c;                                                           // int module_start(size_t bytes, const void* pointer)
        c.op(ZYDIS_MNEMONIC_MOV, {there(4), imm(kHelperStarted)});
        c.to(started, 4);
        c.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
        c.a.ret();
        w.export_symbol("module_start", c.into(w, "module_start"));
    }
    {
        Code c;                                                           // DT_INIT: int init(size_t bytes, const void* pointer, module_start)
        const Label none = c.a.label();
        c.room(8);
        c.op(ZYDIS_MNEMONIC_XOR, {eax, eax});
        c.op(ZYDIS_MNEMONIC_TEST, {rdx, rdx});
        c.a.jump_if(kZero, none);
        c.op(ZYDIS_MNEMONIC_CALL, {rdx});
        c.a.bind(none);
        c.op(ZYDIS_MNEMONIC_ADD, {rsp, imm(8)});
        c.a.ret();
        w.init(c.into(w, "init"));
    }
    {
        Code c;                                                           // uint64_t helper_sum(uint64_t a, uint64_t b)
        c.push(kRbx);
        c.op(ZYDIS_MNEMONIC_LEA, {rbx, mem(8, ZYDIS_REGISTER_RSI, 0, ZYDIS_REGISTER_RSI, 2)});
        c.op(ZYDIS_MNEMONIC_ADD, {rbx, rdi});
        // Its first thread-local variable by a call, the second by its distance. The call and the lea before it have the prefixes that compilers give them, so
        // that a linker finds room for a shorter way.
        c.a.raw({0x66, 0x48, 0x8D, 0x3D});                                // lea rdi, [calls]
        c.a.value<int32_t>(0);
        c.to(calls);
        c.a.raw({0x66, 0x66, 0x48});
        c.call(thread_address);
        c.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(4, ZYDIS_REGISTER_RAX)});
        c.op(ZYDIS_MNEMONIC_ADD, {rbx, rcx});
        c.op(ZYDIS_MNEMONIC_INC, {mem(4, ZYDIS_REGISTER_RAX)});
        c.load(rcx, 8, large);
        c.thread_pointer();
        c.op(ZYDIS_MNEMONIC_ADD, {rbx, mem(8, ZYDIS_REGISTER_RAX, 0, ZYDIS_REGISTER_RCX, 1)});
        c.load(eax, 4, started);
        c.op(ZYDIS_MNEMONIC_ADD, {rax, rbx});
        c.op(ZYDIS_MNEMONIC_POP, {rbx});
        c.a.ret();
        w.export_symbol("helper_sum", c.into(w, "helper_sum"));
    }
    return w.finish().file;
}

static Bytes make_program() {
    ImageWriter w(ImageKind::Program, "eboot", {.link_base = 0x400000});
    const auto kernel = [&](const char* name) { return w.import("libkernel", "libkernel", name); };
    const uint64_t helper_sum = w.import("helper", "helper", "helper_sum"), sleep = kernel("sceKernelUsleep"), clock = kernel("sceKernelClockGettime");
    const uint64_t process_time = stub(w, "stub of sceKernelGetProcessTime", kernel("sceKernelGetProcessTime"));
    const uint64_t results = w.data_bytes(Bytes(sizeof(Results), kUntouched), 16);

    constexpr uint64_t kThreadBytes = 8, kThreadAlignment = 16;
    const int64_t own = -int64_t(ImageWriter::thread_distance(kThreadBytes, kThreadAlignment)), zero = own + 4;       // from the thread pointer
    Bytes initial;
    append(initial, kOwn);
    w.thread_storage(initial, kThreadBytes, kThreadAlignment);

    Code scale;                                                           // uint64_t scale(uint64_t v): only `pointer` knows where it is
    scale.op(ZYDIS_MNEMONIC_LEA, {rax, mem(8, ZYDIS_REGISTER_RDI, 1, ZYDIS_REGISTER_RDI, 2)});
    scale.a.ret();
    const uint64_t pointer = w.data(uint64_t(0));
    w.pointer(pointer, scale.into(w, "scale"));

    Code c;                                                               // int start(const uint64_t* block, void (*at_exit)())
    const auto field = [](size_t offset, unsigned bytes) { return mem(bytes, ZYDIS_REGISTER_RBX, int64_t(offset)); };
    const auto store = [&](size_t offset, const Operand& from, unsigned bytes) { c.op(ZYDIS_MNEMONIC_MOV, {field(offset, bytes), from}); };
    c.push(kRbx);
    c.push(kR12);
    c.room(24);                                                           // a timespec, and the stack is a multiple of 16 again
    c.address(rbx, results);
    c.op(ZYDIS_MNEMONIC_MOV, {r12, rdi});

    // what rdi points to: argc, argv[0], ...
    c.op(ZYDIS_MNEMONIC_MOV, {rax, mem(8, ZYDIS_REGISTER_R12)});
    store(offsetof(Results, arguments), rax, 8);
    c.op(ZYDIS_MNEMONIC_MOV, {rcx, mem(8, ZYDIS_REGISTER_R12, 8)});
    c.op(ZYDIS_MNEMONIC_MOVZX, {eax, mem(1, ZYDIS_REGISTER_RCX)});
    store(offsetof(Results, first_character), eax, 4);

    // the other module, twice: it counts its calls in a variable of this thread
    size_t after_the_call = 0;
    for (size_t i = 0; i < 2; ++i) {
        c.op(ZYDIS_MNEMONIC_MOV, {edi, imm(kAddend)});
        c.op(ZYDIS_MNEMONIC_MOV, {esi, field(offsetof(Results, first_character), 4)});
        c.call_through(helper_sum);
        if (i == 0) after_the_call = c.a.bytes.size();
        store(offsetof(Results, sums) + 8 * i, rax, 8);
    }

    // its own variables of the thread
    c.thread_pointer();
    c.op(ZYDIS_MNEMONIC_ADD, {mem(4, ZYDIS_REGISTER_RAX, own), imm(kOwnAdded)});
    c.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(4, ZYDIS_REGISTER_RAX, own)});
    store(offsetof(Results, own), ecx, 4);
    c.op(ZYDIS_MNEMONIC_MOV, {ecx, mem(4, ZYDIS_REGISTER_RAX, zero)});
    store(offsetof(Results, zero), ecx, 4);

    // through the pointer that a relocation fills in
    c.op(ZYDIS_MNEMONIC_MOV, {edi, imm(kScaled)});
    c.call_through(pointer);
    store(offsetof(Results, pointed), eax, 4);

    // the system: the time around a sleep, and a clock that there is not
    c.call(process_time);
    store(offsetof(Results, before), rax, 8);
    c.op(ZYDIS_MNEMONIC_MOV, {edi, imm(kSleep)});
    c.call_through(sleep);
    store(offsetof(Results, slept), eax, 4);
    c.call(process_time);
    store(offsetof(Results, after), rax, 8);
    c.op(ZYDIS_MNEMONIC_MOV, {edi, imm(kWrongClock)});
    c.op(ZYDIS_MNEMONIC_MOV, {rsi, rsp});
    c.call_through(clock);
    store(offsetof(Results, clock), eax, 4);

    // return after - before < kSleep ? -1 : ((sums[0] + sums[1]) ^ own) + pointed - clock
    const Label too_soon = c.a.label(), done = c.a.label();
    c.op(ZYDIS_MNEMONIC_MOV, {rax, field(offsetof(Results, after), 8)});
    c.op(ZYDIS_MNEMONIC_SUB, {rax, field(offsetof(Results, before), 8)});
    c.op(ZYDIS_MNEMONIC_CMP, {rax, imm(kSleep)});
    c.a.jump_if(kBelow, too_soon);
    c.op(ZYDIS_MNEMONIC_MOV, {eax, field(offsetof(Results, sums), 4)});
    c.op(ZYDIS_MNEMONIC_ADD, {eax, field(offsetof(Results, sums) + 8, 4)});
    c.op(ZYDIS_MNEMONIC_XOR, {eax, field(offsetof(Results, own), 4)});
    c.op(ZYDIS_MNEMONIC_ADD, {eax, field(offsetof(Results, pointed), 4)});
    c.op(ZYDIS_MNEMONIC_SUB, {eax, field(offsetof(Results, clock), 4)});
    c.a.jump(done);
    c.a.bind(too_soon);
    c.op(ZYDIS_MNEMONIC_MOV, {eax, imm(-1)});
    c.a.bind(done);
    store(offsetof(Results, code), eax, 4);
    c.op(ZYDIS_MNEMONIC_ADD, {rsp, imm(24)});
    c.op(ZYDIS_MNEMONIC_POP, {r12});
    c.op(ZYDIS_MNEMONIC_POP, {rbx});
    c.a.ret();
    const uint64_t start = c.into(w, "start");
    w.entry(start);

    // so that the host program finds the table, and knows where the message about a missing helper has to say that the call came from
    w.export_symbol("results", results, SymbolKind::Data, sizeof(Results));
    w.export_symbol("after_the_call", start + after_the_call, SymbolKind::Data);
    return self_of(w.finish().file);
}

static bool write(const std::string& path, const Bytes& bytes) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    f.close();
    if (!f) std::printf("cannot write %s\n", path.c_str());
    return bool(f);
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::string folder = std::string(argv[1]) + "/";
    return write(folder + "helper.prx", make_helper()) && write(folder + "eboot.bin", make_program()) ? 0 : 1;
}
