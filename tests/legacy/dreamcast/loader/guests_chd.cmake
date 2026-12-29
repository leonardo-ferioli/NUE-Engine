# test_chd.cpp opens images with the module chd, which the loader itself does not know.
nue_legacy_require(chd)
set(NUE_TEST_LINK_chd nue_legacy_chd)
