// The console's kernel is an executable at 0x80010000, and there are engines that look at its header there. They find one that says: 32-bit x86, no sections.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {

void add_kernel_image(Kernel& k) {
    constexpr uint32_t kHeader = 0x80;                              // where the DOS header says that the other one is
    const auto put16 = [&](uint32_t offset, uint16_t v) { *k.ptr<uint16_t>(kKernelImage + offset) = v; };
    const auto put32 = [&](uint32_t offset, uint32_t v) { *k.ptr<uint32_t>(kKernelImage + offset) = v; };
    put16(0, 0x5A4D);                                               // MZ
    put32(0x3C, kHeader);
    put32(kHeader, 0x00004550);                                     // PE
    put16(kHeader + 4, 0x014C);                                     // the processor
    put16(kHeader + 6, 0);                                          // sections
    put16(kHeader + 20, 0xE0);                                      // bytes of what follows at 24
    put16(kHeader + 22, 0x0102);                                    // an executable of 32 bits
    put16(kHeader + 24, 0x010B);
    put32(kHeader + 24 + 28, kKernelImage);                         // its base
    put32(kHeader + 24 + 32, kPage);                                // alignment of sections and of the file
    put32(kHeader + 24 + 36, kPage);
    put32(kHeader + 24 + 56, kPage);                                // size of the image, of the headers
    put32(kHeader + 24 + 60, kPage);
    put16(kHeader + 24 + 68, 1);                                    // subsystem: native
    put32(kHeader + 24 + 92, 16);                                   // directories, all empty
}

}  // namespace nue::legacy::xbox::system::mm
