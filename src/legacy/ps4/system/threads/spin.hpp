// A moment of doing nothing, for loops that expect another thread to be done in less time than sleeping takes.
#pragma once

namespace nue::legacy::ps4::system::threads {

inline void breathe() {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ __volatile__("yield");
#endif
}

}  // namespace nue::legacy::ps4::system::threads
