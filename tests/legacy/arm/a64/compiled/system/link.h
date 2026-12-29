/* What the loader tells about a module: the program headers of its file, which are in memory with it. */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef uint16_t Elf64_Half;
typedef uint64_t Elf64_Addr;
typedef struct {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} Elf64_Phdr;
#define ElfW(type) Elf64_##type
#define PT_LOAD 1
#define PT_GNU_EH_FRAME 0x6474E550
struct dl_phdr_info {
    Elf64_Addr dlpi_addr;
    const char* dlpi_name;
    const Elf64_Phdr* dlpi_phdr;
    Elf64_Half dlpi_phnum;
};
#ifdef __cplusplus
extern "C"
#endif
int dl_iterate_phdr(int (*f)(struct dl_phdr_info* info, size_t size, void* user), void* user) __attribute__((visibility("default")));
