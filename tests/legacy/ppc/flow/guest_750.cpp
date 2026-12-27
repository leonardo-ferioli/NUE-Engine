#include "flow/guest.hpp"
int main(int argc, char** argv) { return write_flow_guest(argc, argv, nue::legacy::ppc::Cpu::Gekko); }
