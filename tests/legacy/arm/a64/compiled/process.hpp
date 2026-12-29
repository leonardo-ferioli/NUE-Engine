// A library of the guest in memory with everything around it that its code asks for: the functions that it imports, thread-local variables, threads.
#pragma once
#include "a64/compiled/elf.hpp"
#include "nue_legacy/arm/a64/abi.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace a64_compiled {

class Process {
public:
    // `imports`: the host functions that the library may ask for. One that is not there is a stop with its name when it is called.
    Process(const Library& library, const nue::legacy::arm::A64Module& module, const std::map<std::string, nue::legacy::arm::A64Function>& imports);

    struct Thread {                                                                 // its registers, its stack and its thread-local variables
        explicit Thread(Process& process);
        nue::legacy::arm::A64Context c;
    private:
        std::unique_ptr<uint8_t[]> stack_, block_;
    };
    static Process& of(nue::legacy::arm::A64Context& c) { return *static_cast<Process*>(c.thread); }

    uint64_t address(const std::string& function) const;                            // of an exported one
    uint64_t base() const { return base_; }
    const Library& library() const { return library_; }
    // Calls the exported function on the first thread. "" or why it stopped.
    std::string call(const std::string& function);
    // What the constructors of static objects are for: every one, in their order.
    std::string construct();

    // The import with which a guest starts threads: `count` of them run function(user, number), and all are over when it returns.
    static void run_threads(nue::legacy::arm::A64Context& c, uint64_t function, uint64_t user, uint32_t count);

    // dl_iterate_phdr, by which an unwinder finds the tables: calls function(information, its size, user) for each module. There is one.
    static int32_t tell_modules(nue::legacy::arm::A64Context& c, uint64_t function, uint64_t user);

    struct Stopped : std::runtime_error { using std::runtime_error::runtime_error; };
private:
    std::string guarded(uint64_t address);
    void relocate();

    const Library& library_;
    std::map<std::string, uint64_t> imports_;
    std::unique_ptr<uint8_t[]> memory_;
    uint64_t base_ = 0;
    nue::legacy::arm::A64Host host_;
    nue::legacy::arm::A64Code code_;
    std::unique_ptr<Thread> first_;
};

}  // namespace a64_compiled
