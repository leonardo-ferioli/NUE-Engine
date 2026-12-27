// Writes the guest of the system tests: a function for each instruction, with a name that run.cpp looks up.
#pragma once
#include "guest_asm.hpp"
#include "nue_legacy/ppc/program.hpp"
#include "system/list.hpp"

#include <cstdio>

inline int write_system_guest(int argc, char** argv, nue::legacy::ppc::Cpu cpu) {
    using namespace nue::legacy::ppc;
    using namespace nue::legacy::ppc::test;
    if (argc != 2) return 2;
    const bool wide = tool::profile(cpu).mode64;
    Code c(cpu, 0x80003100);
    const auto special = [&](uint32_t n) {
        c.function("mfspr " + std::to_string(n), {i(Op::mfspr, 3, n), blr()});
        c.function("mtspr " + std::to_string(n), {i(Op::mtspr, n, 3), blr()});
    };
    for (const uint32_t n : kSpecial) special(n);
    for (const uint32_t n : {1u, 8u, 9u}) special(n);
    c.function("mfspr 268", {i(Op::mfspr, 3, 268), blr()});
    c.function("mfspr 269", {i(Op::mfspr, 3, 269), blr()});
    c.function("mftb 268", {i(Op::mftb, 3, 268), blr()});
    c.function("mftb 269", {i(Op::mftb, 3, 269), blr()});
    c.function("mfmsr", {i(Op::mfmsr, 3), blr()});
    c.function("mtmsr", {i(Op::mtmsr, 3), blr()});
    if (wide) {
        c.function("mtmsrd", {i(Op::mtmsrd, 3, 0), blr()});
        c.function("mtmsrd 1", {i(Op::mtmsrd, 3, 1), blr()});
    }
    c.function("sc", {i(Op::sc, {}), i(Op::addi, 3, 3, 1), blr()});
    c.function("rfi", {i(Op::rfi, {}), li(3, 1), blr()});
    c.function("barriers", {i(Op::sync, 0), i(Op::sync, 1), i(Op::sync, 2), i(Op::isync, {}), i(Op::eieio, {}), blr()});
    std::vector<Word> caches;
    for (const Op op : {Op::dcbf, Op::dcbi, Op::dcbst, Op::dcbt, Op::dcbtst, Op::icbi}) { caches.push_back(i(op, 4, 5)); caches.push_back(i(op, 0, 5)); }
    caches.push_back(blr());
    c.function("caches", caches);

    for (int32_t to = 0; to < 32; ++to) {
        const std::string n = " " + std::to_string(to);
        c.function("tw" + n, {i(Op::tw, to, 4, 5), blr()});
        if (wide) c.function("td" + n, {i(Op::td, to, 4, 5), blr()});
        for (const int32_t v : kTrapImmediates) {
            c.function("twi" + n + " " + std::to_string(v), {i(Op::twi, to, 4, v), blr()});
            if (wide) c.function("tdi" + n + " " + std::to_string(v), {i(Op::tdi, to, 4, v), blr()});
        }
    }
    // no part of these consoles' programs that runs
    c.function("stop mfsr", {i(Op::mfsr, 3, 1), blr()});
    c.function("stop mfsrin", {i(Op::mfsrin, 3, 4), blr()});
    c.function("stop mtsr", {i(Op::mtsr, 1, 3), blr()});
    c.function("stop mtsrin", {i(Op::mtsrin, 3, 4), blr()});
    c.function("stop tlbie", {i(Op::tlbie, 3), blr()});
    c.function("stop tlbsync", {i(Op::tlbsync, {}), blr()});
    c.function("stop eciwx", {i(Op::eciwx, 3, 4, 5), blr()});
    c.function("stop ecowx", {i(Op::ecowx, 3, 4, 5), blr()});
    if (wide) {
        c.function("stop mtsrd", {i(Op::mtsrd, 1, 3), blr()});
        c.function("stop mtsrdin", {i(Op::mtsrdin, 3, 4), blr()});
        c.function("stop slbia", {i(Op::slbia, {}), blr()});
        c.function("stop slbie", {i(Op::slbie, 3), blr()});
        c.function("stop rfid", {i(Op::rfid, {}), blr()});
    }
    std::string error;
    if (save(c.program(0x80003100), std::filesystem::path(argv[1]) / "program", &error)) return 0;
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
}
