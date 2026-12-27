// The groups of services and SDK functions of this module, each in a folder of its own. create.cpp (start/) calls them once, before the title starts.
#pragma once
#include "kernel/objects.hpp"

#include <functional>

namespace nue::legacy::nx {

struct Parts {
    Host& host;                                 // with host.kernel(), which is all that a service asks of the kernel: a test makes Parts over its TestKernel
    const SystemConfig& config;
    const ProcessInfo& process;
    kernel::KernelCore* kernel = nullptr;       // for start/ alone; null in the tests of the others
    std::function<void(const std::string& why)> end_title;                                  // set by create.cpp: a title that exits through its applet, fatal:u
    std::function<void(uint32_t)> notify_applet;                                            // set by add_application(): messages of the operating system (4 exit, 15 focus, 30 mode ...)
};
void add_core_services(Parts& parts);           // services/core/: sm:, lm, set, set:sys, apm, csrng, pl:u, fatal:u, and those that accept everything (prepo:u, pctl, friend:u, ...)
void add_application(Parts& parts);             // services/application/: appletOE, nn::oe, nn::applet, acc:u0, nn::account, aoc:u, library applets
void add_time(Parts& parts);                    // services/time/: time:u, nn::time
void add_files(Parts& parts);                   // files/: fsp-srv, nn::fs, saves, the image of the RomFS
void add_modules(Parts& parts);                 // start/: ldr:ro, nn::ro

}  // namespace nue::legacy::nx
