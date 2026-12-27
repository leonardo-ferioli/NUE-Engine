#include "quantized/make.hpp"
int main(int argc, char** argv) { return write_quantized_guest(argc, argv, nue::legacy::ppc::Cpu::Espresso); }
