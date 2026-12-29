# The guests of the bridge's tests: a program, and two overlays for one address, each recompiled by itself as a project does it. make_overlays.cpp writes both, and each guest takes its own.
nue_mips_guest(ps1_bridge_main MAKER make_main.cpp LINK nue_legacy_ps1_bridge)
nue_mips_guest(ps1_bridge_first MAKER make_overlays.cpp LINK nue_legacy_ps1_bridge)
nue_mips_guest(ps1_bridge_second MAKER make_overlays.cpp LINK nue_legacy_ps1_bridge)
set(NUE_TEST_LINK_machine nue_guest_ps1_bridge_main)
set(NUE_TEST_LINK_interrupts nue_guest_ps1_bridge_main)
set(NUE_TEST_LINK_overlays nue_guest_ps1_bridge_main nue_guest_ps1_bridge_first nue_guest_ps1_bridge_second)
