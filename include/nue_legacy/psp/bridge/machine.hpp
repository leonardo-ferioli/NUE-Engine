// The machine that a recompiled PSP program runs in: memory, code, and the libraries that its imports are bound to. Which guest thread runs is the kernel's business (psp/system), on strands.
//
//   auto machine = Machine::create({}, &error);
//   machine->add_library(ctrl_library());                          every module's tables
//   machine->add_code(my_game_module);                              its bytes are in memory (psp/loader); binds its imports
//   machine->missing_imports()                                      what nobody provides: it stops with its name when it is called
#pragma once

#include "nue_legacy/guest_memory.hpp"
#include "nue_legacy/mips/function_table.hpp"
#include "nue_legacy/mips/strand.hpp"
#include "nue_legacy/psp/psp.hpp"

#include <map>
#include <memory>
#include <string>

namespace nue::legacy::psp {

class Machine final : public mips::Host<Context> {
public:
    struct Options { uint32_t ram_bytes = 32u << 20; };                                  // 64 MiB for titles that ask for the later models' memory
    static std::unique_ptr<Machine> create(const Options& options, std::string* error);
    ~Machine() override;

    uint8_t* base() const { return memory_->base(); }
    ArenaMemory& arena() { return *memory_; }                                            // committed: scratchpad, VRAM, RAM
    uint32_t ram_bytes() const { return options_.ram_bytes; }
    mips::FunctionTable<Context>& functions() { return functions_; }
    mips::Clock& clock() { return clock_; }
    void set_service(unsigned number, void* object) { services_[number] = object; }
    void prepare(Context& ctx) const;                                                      // a context for a new guest thread: attached, with the registers a thread starts with

    void add_library(const Library& library);                                              // two with the same name add up
    const Export* find(const char* library, uint32_t nid) const;
    // Registers the module's sections where they are linked (or at `address` for a relocatable one) and binds its imports to the libraries, and to the exports of modules added before.
    void add_code(const mips::CodeModule<Context>& module, uint32_t address = 0);
    void remove_code(const mips::CodeModule<Context>& module);
    void export_function(const char* library, uint32_t nid, uint32_t address);              // a function that a guest module offers to others
    struct Missing { std::string library, name; uint32_t nid; };
    const std::vector<Missing>& missing_imports() const { return missing_; }

    // The kernel's hook: called at checkpoints (loops, when the code was made with them) and by add-ons that want the scheduler to look.
    void set_scheduler(std::function<void(Context& ctx)> scheduler) { scheduler_ = std::move(scheduler); }
    template <class R = void, class... A> R call(Context& ctx, uint32_t address, A... arguments) { return mips::call_guest<Env, R>(ctx, base(), address, arguments...); }

    // ---- mips::Host
    void run(Context& ctx, uint8_t* base, uint32_t until) override { functions_.run(ctx, base, until); }
    void checkpoint(Context& ctx, uint8_t* base) override;
    void missing(Context& ctx, uint8_t* base) override;                                    // names the import when ctx.pc is the stub of one
    void breakpoint(Context& ctx, uint8_t* base, uint32_t pc, uint32_t code) override;
    uint64_t cop0_read(Context& ctx, unsigned reg) override;
    void cop0_write(Context& ctx, unsigned reg, uint64_t value) override;

private:
    explicit Machine(const Options& options) : options_(options) {}
    Options options_;
    std::unique_ptr<ArenaMemory> memory_;
    mips::FunctionTable<Context> functions_{Memory::code_mask};
    mips::Clock clock_;
    void* services_[kServiceCount] = {};
    std::vector<Library> libraries_;
    std::map<std::pair<std::string, uint32_t>, uint32_t> guest_exports_;
    std::map<uint32_t, Missing> stubs_;                                                     // unbound, by address
    std::vector<Missing> missing_;
    std::function<void(Context&)> scheduler_;
};

}  // namespace nue::legacy::psp
