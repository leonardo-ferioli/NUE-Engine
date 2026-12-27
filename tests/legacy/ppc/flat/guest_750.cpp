#include "flat/guest.hpp"
int main(int argc, char** argv) { return write_flat_guest(argc, argv, nue::legacy::ppc::Cpu::Gekko); }
