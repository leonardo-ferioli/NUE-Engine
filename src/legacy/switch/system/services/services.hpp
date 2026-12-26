// The groups of services and SDK functions of this module, each in a folder of its own. create.cpp (start/) calls them once, before the title starts.
#pragma once
#include "kernel/objects.hpp"

namespace nue::legacy::nx {

struct Parts {
    Host& host;
    kernel::KernelCore& kernel;
    const SystemConfig& config;
    const ProcessInfo& process;
    std::function<void(uint32_t)> notify_applet;                                            // set by add_application(): messages of the operating system (4 exit, 15 focus, 30 mode ...)
    std::function<void()> vblank;                                                           // set by whoever has nn::vi's event
};
void add_core_services(Parts& parts);           // services/core/: sm:, lm, set, set:sys, apm, csrng, pl:u, fatal:u, and those that accept everything (prepo:u, pctl, friend:u, ...)
void add_application(Parts& parts);             // services/application/: appletOE, nn::oe, nn::applet, acc:u0, nn::account, aoc:u, library applets
void add_time(Parts& parts);                    // services/time/: time:u, nn::time
void add_files(Parts& parts);                   // files/: fsp-srv, nn::fs, saves, the image of the RomFS
void add_modules(Parts& parts);                 // start/: ldr:ro, nn::ro

}  // namespace nue::legacy::nx
