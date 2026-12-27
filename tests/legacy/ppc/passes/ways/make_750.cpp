#include "passes/ways/make.hpp"
int main(int argc, char** argv) {
    using namespace nue::legacy::ppc;
    if (argc != 2) return 2;
    return test::save_both(test::Ways(Cpu::Gekko).program(), argv);
}
