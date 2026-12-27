// In place of a test whose guest nobody can assemble here.
#include <cstdio>

int main() {
    std::printf("skipped: CMake found no GNU assembler for PowerPC (Debian and Ubuntu: binutils-powerpc-linux-gnu and binutils-powerpc64-linux-gnu)\n");
    return 77;
}
